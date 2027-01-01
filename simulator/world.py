#!/usr/bin/env python3
"""A small internet in one container, with the real services on it. It runs inside the container; the flows in network/ call it, step by step.

    world.py up         the networks: five regions far apart, 20 supernodes, and 100 edges: 60 in 15 homes of four, 20 alone in a home, 20 in the open
    world.py measure    is the small internet as it should be? Without our network on it
    world.py start      the services start with 19 supernodes, until each edge has two of them
    world.py quiet      nobody sends anything: what the network itself needs
    world.py mesh       each edge sends to each other one: 9,900 ways
    world.py bulk       TCP as fast as it goes
    world.py faults     supernodes come, stop and die, a region and homes lose the internet, while 1,000 flows go on
    world.py detours    cables between regions get slow, then six of the ten break: ways over three and four supernodes
    world.py after      and is all well again?
    world.py verdict    what was good and what was not; fails when something was not

Each step writes /out/STEP.json. Homes are behind NAT, and all have the same addresses inside, as real ones. With SIM_FAST=1 the supernodes pass
packets on in the kernel (XDP): only a container of root may do that."""
import concurrent.futures as cf, glob, json, math, os, random, re, signal, statistics as st, subprocess as sp, sys, time

OUT, BIN, SIM = "/out", "/sim/bin", "/sim/run"
REGIONS = ["europe", "america", "asia", "brazil", "australia"]
# One way in ms, as light and cables have it between such places.
FAR = {(0, 1): 45, (0, 2): 90, (0, 3): 95, (0, 4): 135, (1, 2): 80, (1, 3): 60, (1, 4): 75, (2, 3): 150, (2, 4): 50, (3, 4): 140}
# One way in ms, Mbit/s from it and to it, packets that wait at most, and loss in %: a supernode, an edge in the open, a home.
SUPER, OPEN, HOME = (0.3, 1000, 1000, 2000, 0), (1, 500, 500, 1500, 0), (5, 50, 250, 500, 0.02)
FAR_LOSS = 0.01
FAST = os.environ.get("SIM_FAST") == "1"
# What XDP sends does not wait in the queue of the cable, so then the whole way to and from a supernode is made on the other end.
if FAST: SUPER_IN, SUPER_OUT = 2 * SUPER[0], 0
else: SUPER_IN = SUPER_OUT = SUPER[0]
PER_REGION = dict(supers=4, houses=3, in_house=4, lone=4, open=4)
random.seed(1)

def world():
    """All nodes, by name: region, home ("" = in the open), where it hangs, its number there, and its address on the small internet."""
    w = {}
    for r in range(5):
        for i in range(4): w["s%d" % (r + 5 * i)] = dict(kind="super", region=r, home="", at="r%d" % r, k=1 + i)
        for i in range(4): w["p%d%d" % (r, i)] = dict(kind="edge", region=r, home="", at="r%d" % r, k=11 + i)
        for h in range(7):
            for i in range(4 if h < 3 else 1): w["e%d%d%d" % (r, h, i)] = dict(kind="edge", region=r, home="h%d%d" % (r, h), at="h%d%d" % (r, h), k=11 + i)
    for n in w.values(): n["ip"] = "192.168.1.%d" % n["k"] if n["home"] else "10.%d.%d.2" % (10 + n["region"], n["k"])
    return w
W = world(); SUPERS = sorted((n for n in W if W[n]["kind"] == "super"), key=lambda n: int(n[1:])); EDGES = [n for n in W if W[n]["kind"] == "edge"]
HOMES = sorted({W[n]["home"] for n in EDGES} - {""}); NODES = SUPERS + EDGES; LATE = "s19"

pool = cf.ThreadPoolExecutor(24)
def each(f, xs): return dict(zip(xs, pool.map(f, xs)))
def sh(c, give=None, ok=False):
    r = sp.run(c, input=give, capture_output=True, text=True)
    if r.returncode and not ok: raise SystemExit("%s\n%s%s" % (c, r.stdout, r.stderr))
    return r.stdout
def net(n): return "/run/netns/" + n
# `ip netns exec` wants to mount /sys, and that is not for a container without root outside.
def inside(n, *c, give=None, ok=False): return sh(["nsenter", "--net=" + net(n)] + list(c), give, ok)
def ip(n, *lines): inside(n, "ip", "-b", "-", give="\n".join(lines) + "\n")
def keep(step, x): json.dump(x, open("%s/%s.json" % (OUT, step), "w"), indent=1); return x
def had(step):
    try: return json.load(open("%s/%s.json" % (OUT, step)))
    except OSError: return {}
def slow(n, dev, ms, mbit, room, loss):
    inside(n, "tc", "qdisc", "replace", "dev", dev, "root", "netem", "limit", str(room), *(["delay", "%sms" % ms] if ms else []), *(["loss", "%s%%" % loss] if loss else []), *(["rate", "%smbit" % mbit] if mbit else []))
    # Each packet alone, as on a real cable: else sixty go through or are lost as if they were one.
    inside(n, "ethtool", "-K", dev, "tx", "off", "tso", "off", "gso", "off", "gro", "off", ok=True)

# --- the small internet

def up():
    t = time.time()
    most = open("/sys/fs/cgroup/pids.max").read().strip()
    if most != "max" and int(most) < 8000: raise SystemExit("this container may have %s threads, and it needs 8000: podman update --pids-limit 8000" % most)
    os.makedirs(SIM, exist_ok=True); os.makedirs("/sys/fs/cgroup/nodes", exist_ok=True)
    for f in glob.glob(OUT + "/*.json") + [f for f in glob.glob(OUT + "/*.txt") if not f.endswith("/up.txt")]: os.remove(f)
    places = ["r%d" % r for r in range(5)] + HOMES + NODES
    each(lambda n: sh(["ip", "netns", "add", n]), places)
    def ready(n):
        ip(n, "link set lo up")
        if n[0] in "rh": inside(n, "sh", "-c", "echo 1 > /proc/sys/net/ipv4/ip_forward")
        if n[0] == "h": ip(n, "link add lan type bridge mcast_snooping 0", "addr add 192.168.1.1/24 dev lan", "link set lan up")
    each(ready, places)
    def cable(a, x, b, y): sh(["ip", "link", "add", x, "netns", a, "type", "veth", "peer", "name", y, "netns", b])
    def far(p):
        (a, b), ms = p; A, B = "r%d" % a, "r%d" % b; cable(A, "to" + B, B, "to" + A); link = "10.0.%d" % (a * 8 + b)
        for me, other, x, y, o in ((A, B, 1, 2, b), (B, A, 2, 1, a)):
            ip(me, "addr add %s.%d/30 dev to%s" % (link, x, other), "link set to%s up" % other); slow(me, "to" + other, ms, 0, 200000, FAR_LOSS)
        for me, other, y, o in ((A, B, 2, b), (B, A, 1, a)): ip(me, "route add 10.%d.0.0/16 via %s.%d" % (10 + o, link, y))
    each(far, list(FAR.items()))
    def hang(n, r, k, how):
        """A node or a home on the router of its region."""
        R, sub = "r%d" % r, "10.%d.%d" % (10 + r, k); ms, out, back, room, loss = how
        cable(n, "wan", R, n); ip(R, "addr add %s.1/30 dev %s" % (sub, n), "link set %s up" % n); ip(n, "addr add %s.2/30 dev wan" % sub, "link set wan up", "route add default via %s.1" % sub)
        sup = how is SUPER; slow(n, "wan", SUPER_OUT if sup else ms, out, room, loss); slow(R, n, SUPER_IN if sup else ms, back, room, loss)
    each(lambda n: hang(n, W[n]["region"], W[n]["k"], SUPER if W[n]["kind"] == "super" else OPEN), [n for n in NODES if not W[n]["home"]])
    def house(h):
        hang(h, int(h[1]), 21 + int(h[2]), HOME)
        # As the box of a provider: one address for all, and nobody comes in who was not asked.
        inside(h, "nft", "-f", "-", give="""table ip home {
 chain out { type nat hook postrouting priority 100; oifname "wan" masquerade random; }
 chain through { type filter hook forward priority 0; policy drop; iifname "lan" accept; ct state established,related accept; }
}""")
    each(house, HOMES)
    def room(n):
        h = W[n]["home"]; cable(n, "wan", h, n); ip(h, "link set %s master lan" % n, "link set %s up" % n)
        ip(n, "addr add %s/24 dev wan" % W[n]["ip"], "link set wan up", "route add default via 192.168.1.1")
    each(room, [n for n in NODES if W[n]["home"]])
    # Linux leaves packets of XDP waiting at the end of a virtual cable, unless there is a program of XDP there too. A real card does not need it.
    if FAST:
        for r in range(5):
            c = sp.Popen(["nsenter", "--net=" + net("r%d" % r), BIN + "/hmycelium_supernode", "cable", ",".join(s for s in SUPERS if W[s]["region"] == r)], env=dict(os.environ, HOME="/root", USER="root"), stdin=sp.DEVNULL, stdout=sp.PIPE, stderr=sp.STDOUT, text=True, start_new_session=True)
            said = c.stdout.readline().strip()
            if said != "ready": raise SystemExit("cable: " + said)
    print("%d networks, %d nodes, in %.1f s" % (len(places), len(NODES), time.time() - t))

# --- traffic

def near_ms(n): return HOME[0] if W[n]["home"] else SUPER[0] if W[n]["kind"] == "super" else OPEN[0]
def straight_ms(a, b):
    """The shortest way there is, one way."""
    x, y = W[a], W[b]
    return 0.0 if x["home"] and x["home"] == y["home"] else near_ms(a) + near_ms(b) + (0 if x["region"] == y["region"] else FAR[tuple(sorted((x["region"], y["region"])))])
def kind_of(a, b):
    x, y = W[a], W[b]
    return "in one home" if x["home"] and x["home"] == y["home"] else "in one region" if x["region"] == y["region"] else "far apart"
def load(what, name, nodes, flows, secs, rate=1, size=128, gap=300, wait=True):
    at = {n: i for i, (n, _) in enumerate(nodes)}; f = "%s/%s.load" % (SIM, name)
    open(f, "w").write("run %g %g %d %d\n" % (secs, rate, size, gap) + "".join("node %s %s\n" % (net(n), a) for n, a in nodes) + "".join("flow %d %d\n" % (at[a], at[b]) for a, b in flows))
    p = sp.Popen([BIN + "/load", what, f], stdout=open(f + ".out", "w"), stderr=sp.PIPE, text=True)
    return (lambda: heard(p, f, [n for n, _ in nodes])) if not wait else heard(p, f, [n for n, _ in nodes])
def heard(p, f, names):
    e = p.communicate()[1]
    if p.returncode: raise SystemExit("load: " + e)
    out, start = [], 0
    for l in open(f + ".out"):
        if l.startswith("start"): start = int(l.split()[1]) / 1e6; continue
        if l.startswith("bulk"): w = l.split(); out.append(dict(a=names[int(w[1])], b=names[int(w[2])], mbit=float(w[3]), again=int(w[4]), rtt=int(w[5]) / 1000)); continue
        head, took, gaps, lost = l.split("|"); w = head.split(); x, y = names[int(w[1])], names[int(w[2])]
        out.append(dict(a=x, b=y, sent=int(w[3]), unsent=int(w[4]), got=int(w[5]), twice=int(w[6]), late=int(w[7]), took={int(k): int(v) for k, v in (z.split(":") for z in took.split())},
            gaps=[(int(a) / 1e6, int(b) / 1e6) for a, b in (z.split(":") for z in gaps.split())], lost=[(start + int(a), int(b)) for a, b in (z.split(":") for z in lost.split())]))
    return out
def at_part(took, part):
    """The time in ms that this part of all packets did not go over."""
    n, want = 0, part * sum(took.values())
    for k in sorted(took):
        n += took[k]
        if n >= want: return 1.0025 ** (k + 0.5) / 1000
    return 0.0
def summed(flows):
    took = {}
    for f in flows:
        for k, v in f["took"].items(): took[k] = took.get(k, 0) + v
    sent, got = sum(f["sent"] for f in flows), sum(f["got"] for f in flows)
    return dict(ways=len(flows), sent=sent, got=got, lost=sent - got, lost_percent=round(100 * (sent - got) / max(sent, 1), 4), twice=sum(f["twice"] for f in flows), late=sum(f["late"] for f in flows), unsent=sum(f["unsent"] for f in flows),
        silent=sum(f["got"] == 0 for f in flows), p50=round(at_part(took, .5), 3), p90=round(at_part(took, .9), 3), p99=round(at_part(took, .99), 3), most=round(at_part(took, 1), 3))
def by_kind(flows): return {k: summed(v) for k in ("in one home", "in one region", "far apart") if (v := [f for f in flows if kind_of(f["a"], f["b"]) == k])}
def longer(flows):
    """What each way takes more than the shortest one: in ms, and as a factor for those far apart."""
    more = sorted(at_part(f["took"], .5) - straight_ms(f["a"], f["b"]) for f in flows if f["got"]); far = sorted(at_part(f["took"], .5) / straight_ms(f["a"], f["b"]) for f in flows if f["got"] and kind_of(f["a"], f["b"]) == "far apart")
    return dict(more_ms_p50=round(st.median(more), 3), more_ms_p99=round(more[int(len(more) * .99)], 3), more_ms_most=round(more[-1], 3), far_factor_p50=round(st.median(far), 3), far_factor_most=round(far[-1], 3))

def measure():
    """The small internet by itself: between all that are in the open, against what we asked for."""
    bare = [n for n in NODES if not W[n]["home"]]; flows = [(a, b) for a in bare for b in bare if a != b]
    got = load("packets", "measure", [(n, "::ffff:" + W[n]["ip"]) for n in bare], flows, 5, 4)
    off = sorted(at_part(f["took"], .5) - straight_ms(f["a"], f["b"]) for f in got if f["got"])
    x = keep("measure", dict(all=summed(got), off_ms_p50=round(st.median(off), 3), off_ms_least=round(off[0], 3), off_ms_most=round(off[-1], 3)))
    print("%d ways, lost %.3f%%, and the time of a way is %.2f to %.2f ms from what it should be" % (len(got), x["all"]["lost_percent"], x["off_ms_least"], x["off_ms_most"]))

# --- the services

def env(n): return dict(os.environ, HOME="/root", USER="root", MYCELIUM_TEST_NAME="test_" + n)
def program(n): return BIN + "/hmycelium_" + ("supernode" if n in SUPERS else "edge")
def ask(n, *words): return sp.run([program(n)] + list(words), env=env(n), capture_output=True, text=True, timeout=30)
def state(n, what="status"):
    try: return json.loads(ask(n, what, "--json").stdout)
    except (ValueError, sp.TimeoutExpired): return {}
def spawn(n):
    g = "/sys/fs/cgroup/nodes/" + n; os.makedirs(g, exist_ok=True)
    p = sp.Popen(["sh", "-c", 'echo $$ > "$0/cgroup.procs"; exec nsenter --net="$1" "$2" --server', g, net(n), program(n)], env=env(n), stdin=sp.DEVNULL, stdout=open("%s/%s.log" % (SIM, n), "a"), stderr=sp.STDOUT, start_new_session=True)
    return p
def pids(n):
    try: return [int(p) for p in open("/sys/fs/cgroup/nodes/%s/cgroup.procs" % n).read().split()]
    except OSError: return []
def end(n, how=signal.SIGTERM):
    for p in pids(n): os.kill(p, how)
def wait_for(what, f, names, secs):
    """When each was so far, in seconds from now."""
    t, left, out = time.time(), list(names), {}
    while left and time.time() - t < secs:
        now = each(f, left)
        for n in left:
            if now[n]: out[n] = time.time() - t
        left = [n for n in left if n not in out]
        if left: time.sleep(0.1)
    if left: raise SystemExit("%s: not within %d s: %s\n%s" % (what, secs, " ".join(left[:12]), json.dumps(state(left[0]), indent=1)))
    return out
def spread(xs): xs = sorted(xs); return dict(p50=round(st.median(xs), 2), p90=round(xs[int(len(xs) * .9)], 2), most=round(xs[-1], 2)) if xs else {}
def has_two(n): s = state(n); return s.get("attached") and s.get("ready") == 2
def knows_all(others): return lambda n: (s := state(n)).get("edges_all") == len(EDGES) and s.get("links") == others and s.get("all_told")
def give(names, supers):
    keys = had("keys"); f = "%s/list%d" % (SIM, len(supers))
    open(f, "w").write("".join("%d %s %s:9660 %s\n" % (int(s[1:]), keys[s]["key"], W[s]["ip"], REGIONS[W[s]["region"]]) for s in supers))
    each(lambda n: ask(n, "supernodes", f), names)

def start():
    for n in NODES: spawn(n)
    wait_for("each has a key", lambda n: state(n).get("key"), NODES, 60)
    keep("keys", {n: dict(key=s["key"], address=s["address"]) for n, s in each(state, NODES).items()})
    each(lambda n: ask(n, "set", "interface", "sn0"), EDGES)
    if FAST: each(lambda n: ask(n, "set", "fast", "wan"), SUPERS)
    first = [s for s in SUPERS if s != LATE]; give(SUPERS, first); t = time.time(); give(EDGES, first)
    two = wait_for("each edge has two supernodes", has_two, EDGES, 60); told = wait_for("each supernode knows all edges", knows_all(len(first) - 1), first, 60)
    s = each(state, EDGES); keys = had("keys"); here = {"s%d" % s[e]["supernode"] for e in EDGES}
    own = sum(W["s%d" % s[e]["supernode"]]["region"] == W[e]["region"] for e in EDGES); homes = sum(s[e]["neighbours"] == (3 if W[e]["home"] and int(W[e]["home"][2]) < 3 else 0) for e in EDGES)
    x = keep("start", dict(two_s=spread(two.values()), all_told_s=round(time.time() - t, 2), close=own, neighbours_right=homes, supers_used=len(here)))
    print("all edges have two supernodes after %.1f s; %d of %d took one of their own region at once; %d know just who is in their home" % (x["two_s"]["most"], own, len(EDGES), homes))

def worked():
    """Microseconds of processor each node had, and its bytes and packets on the cable."""
    out = {}
    for n in NODES:
        try: us = int(re.search(r"usage_usec (\d+)", open("/sys/fs/cgroup/nodes/%s/cpu.stat" % n).read()).group(1))
        except OSError: us = 0
        out[n] = [us]
    def wire(n): l = [l for l in inside(n, "cat", "/proc/net/dev").splitlines() if "wan:" in l][0].split(":")[1].split(); return [int(l[0]), int(l[1]), int(l[8]), int(l[9])]
    for n, v in each(wire, NODES).items(): out[n] += v
    return out
def between(a, b, secs, names):
    d = [[y - x for x, y in zip(a[n], b[n])] for n in names]
    return dict(cpu_percent=round(st.mean(v[0] for v in d) / secs / 1e4, 3), cpu_percent_most=round(max(v[0] for v in d) / secs / 1e4, 3), in_bits=round(st.mean(v[1] for v in d) * 8 / secs), out_bits=round(st.mean(v[3] for v in d) * 8 / secs),
        in_packets=round(st.mean(v[2] for v in d) / secs, 2), out_packets=round(st.mean(v[4] for v in d) / secs, 2))
def memory(n):
    for p in pids(n):
        s = open("/proc/%d/status" % p).read(); return int(re.search(r"RssAnon:\s+(\d+)", s).group(1)) / 1024, int(re.search(r"Threads:\s+(\d+)", s).group(1))
    return 0, 0

def quiet():
    time.sleep(6); s = each(state, EDGES); own = sum(W["s%d" % s[e]["supernode"]]["region"] == W[e]["region"] for e in EDGES); a, t = worked(), time.time(); time.sleep(10); b, secs = worked(), time.time() - t; m = each(memory, NODES)
    x = keep("quiet", dict(close=own, secs=round(secs, 1), edge=between(a, b, secs, EDGES), super=between(a, b, secs, [s for s in SUPERS if s != LATE]),
        edge_mb=round(st.mean(m[n][0] for n in EDGES), 1), super_mb=round(st.mean(m[n][0] for n in SUPERS), 1), edge_threads=m[EDGES[0]][1], super_threads=m["s0"][1]))
    print("an edge: %.2f%% of a core, %d bit/s out, %.1f MB; a supernode: %.2f%% of a core, %d bit/s out, %.1f MB" % (x["edge"]["cpu_percent"], x["edge"]["out_bits"], x["edge_mb"], x["super"]["cpu_percent"], x["super"]["out_bits"], x["super_mb"]))

def traffic(names): return each(lambda n: state(n, "traffic"), names)
def added(a, b): return {k: sum(b[n].get(k, 0) - a[n].get(k, 0) for n in a) for k in next(iter(b.values()))}
def ours(): keys = had("keys"); return [(e, keys[e]["address"]) for e in EDGES]
def mesh_of(name, secs, rate):
    flows = [(a, b) for a in EDGES for b in EDGES if a != b]; supers = [s for s in SUPERS if pids(s)]
    # One round first: all make their keys with each other then, 4,950 pairs at once.
    first = load("packets", name + "_first", ours(), flows, 2, 1)
    time.sleep(0.6); tr, te, a, t = traffic(supers), traffic(EDGES), worked(), time.time(); got = load("packets", name, ours(), flows, secs, rate); b, spent = worked(), time.time() - t; time.sleep(0.6); tr2, te2 = traffic(supers), traffic(EDGES)
    json.dump([dict(a=f["a"], b=f["b"], got=f["got"], took=f["took"]) for f in got], open(SIM + "/last.json", "w"))
    passed = added(tr, tr2); us = sum(b[s][0] - a[s][0] for s in supers); eus = sum(b[e][0] - a[e][0] for e in EDGES); sent = sum(f["sent"] for f in got)
    return dict(secs=secs, rate=rate, first=summed(first), all=summed(got), kinds=by_kind(got), longer=longer(got), passed=passed, edges=added(te, te2), passes_each=round((passed["by_program"] + passed["by_kernel"]) / max(1, sum(f["sent"] for f in got if kind_of(f["a"], f["b"]) != "in one home")), 3),
        us_per_pass=round(us / max(passed["by_program"], 1), 2), us_per_packet_edge=round(eus / max(1, 2 * sent), 2), work=dict(edge=between(a, b, spent, EDGES), super=between(a, b, spent, supers)), load_of_machine=os.getloadavg()[0])
def said(x):
    print("%d ways, %d packets, lost %.3f%%, twice %d, ways without any answer %d" % (x["all"]["ways"], x["all"]["sent"], x["all"]["lost_percent"], x["all"]["twice"], x["all"]["silent"]))
    for k, v in x["kinds"].items(): print("  %-14s half %8.2f ms, 99%% %8.2f ms, lost %.3f%%" % (k, v["p50"], v["p99"], v["lost_percent"]))
def mesh(): said(keep("mesh", mesh_of("mesh", 15, 2)))

def bulk():
    """One connection at a time, with our network and without where that is possible; then all at once."""
    def one(name, pairs, secs=5, bare=False):
        names = sorted({x for p in pairs for x in p}); addresses = {n: "::ffff:" + W[n]["ip"] for n in names} if bare else dict(ours())
        return load("bulk", name, [(n, addresses[n]) for n in names], pairs, secs)
    # Three pairs at once, each on cables and with a supernode of its own. In a home nothing but the processor is the limit: there one.
    cases = [("in one home", [("e000", "e001")], True), ("both in the open, one region", [("p%d0" % r, "p%d1" % r) for r in (0, 1, 2)], True), ("both in the open, far apart", [("p02", "p12"), ("p22", "p42"), ("p13", "p32")], True),
        ("from home to home, one region", [("e%d10" % r, "e%d20" % r) for r in (0, 1, 2)], False), ("from the open to a home far away", [("p03", "e130"), ("p23", "e430"), ("p33", "e140")], False)]
    out = []
    for k, (what, p, can) in enumerate(cases):
        r = dict(what=what, ours=one("b%d" % k, p))
        if can: r["bare"] = one("n%d" % k, p, bare=True)
        for x in ("ours", "bare"):
            if x in r: r[x + "_mbit"] = round(st.median(f["mbit"] for f in r[x]), 1)
        out.append(r); print("  %-34s %7.1f Mbit/s%s" % (what, r["ours_mbit"], ", without our network %.1f" % r["bare_mbit"] if can else ""))
    e = EDGES[:]; random.shuffle(e); pairs = list(zip(e[:50], e[50:])); supers = [s for s in SUPERS if pids(s)]; a, t = worked(), time.time(); both = one("all", pairs, 6); b = worked(); secs = time.time() - t
    x = keep("bulk", dict(cases=out, together=dict(pairs=50, mbit=round(sum(f["mbit"] for f in both)), least=min(f["mbit"] for f in both), none=sum(f["mbit"] == 0 for f in both), work=dict(edge=between(a, b, secs, EDGES), super=between(a, b, secs, supers)))))
    print("  50 connections at once: %d Mbit/s together" % x["together"]["mbit"])

# --- what goes wrong

def link(a, b, how):
    a, b = sorted((a, b)); at = "10.0.%d" % (a * 8 + b); inside("r%d" % a, "ip", "link", "set", "tor%d" % b, how)
    # Linux forgets the ways over a cable that was down.
    if how == "up": ip("r%d" % a, "route replace 10.%d.0.0/16 via %s.2" % (10 + b, at)); ip("r%d" % b, "route replace 10.%d.0.0/16 via %s.1" % (10 + a, at))
def links(r, how):
    for o in range(5):
        if o != r: link(r, o, how)
def wan(h, how):
    R = "r" + h[1]; inside(R, "ip", "link", "set", h, how)
    if how == "up": ip(h, "route replace default via 10.%d.%d.1" % (10 + int(h[1]), 21 + int(h[2])))
def used():
    c = {}
    for s in each(state, EDGES).values(): c["s%d" % s.get("supernode", -1)] = c.get("s%d" % s.get("supernode", -1), 0) + 1
    return c

def faults():
    flows = []
    for a in EDGES:
        mate = [b for b in EDGES if b != a and W[b]["home"] and W[b]["home"] == W[a]["home"]]; to = random.sample(mate, min(2, len(mate)))
        flows += [(a, b) for b in to + random.sample([b for b in EDGES if b != a and b not in to], 10 - len(to))]
    log, t0 = [], time.time()
    def both(): return traffic(SUPERS), traffic(EDGES)
    def event(at, what, f, cut=lambda a, b: False, back=False, until=0):
        time.sleep(max(0, t0 + at - 0.9 - time.time())); counts = both(); time.sleep(max(0, t0 + at - time.time())); t = time.time(); f(); log.append(dict(what=what, at=t, took=round(time.time() - t, 2), cut=cut, back=back, counts=counts))
    first = both(); t0 = time.time(); done = load("packets", "faults", ours(), flows, 128, 20, wait=False); homes = HOMES[1::7]; c = used(); busy = sorted((s for s in SUPERS if c.get(s)), key=lambda s: -c[s]); one = busy[0]; two = next(s for s in busy if W[s]["region"] != W[one]["region"])
    asia = [s for s in SUPERS if W[s]["region"] == 2]; half = random.sample(SUPERS, 10); again = random.sample(EDGES, 20)
    event(3, "a 20th supernode comes, all get the new list", lambda: give(NODES, SUPERS))
    event(12, "a supernode is stopped (%s, with %d edges)" % (one, c[one]), lambda: end(one)); event(20, "it comes back", lambda: spawn(one))
    event(28, "a supernode is killed (%s, with %d edges)" % (two, c[two]), lambda: end(two, signal.SIGKILL)); event(36, "it comes back", lambda: spawn(two))
    event(44, "all four supernodes of asia are killed", lambda: [end(s, signal.SIGKILL) for s in asia]); event(54, "they come back", lambda: [spawn(s) for s in asia])
    far = lambda a, b: (W[a]["region"] == 3) != (W[b]["region"] == 3)
    event(64, "brazil is cut off from the rest for 8 s", lambda: links(3, "down"), far); event(72, "the cables of brazil work again", lambda: links(3, "up"), far, True)
    shut = lambda a, b: W[a]["home"] != W[b]["home"] and (W[a]["home"] in homes or W[b]["home"] in homes)
    event(82, "%d homes lose the internet for 5 s" % len(homes), lambda: each(lambda h: wan(h, "down"), homes), shut); event(87, "they have it again", lambda: each(lambda h: wan(h, "up"), homes), shut, True)
    event(95, "the boxes of all 35 homes forget who talks (NAT)", lambda: each(lambda h: inside(h, "conntrack", "-F"), HOMES))
    event(103, "half of all supernodes are killed at once", lambda: [end(s, signal.SIGKILL) for s in half]); event(114, "they come back", lambda: [spawn(s) for s in half])
    got = done(); out = []; last = both()
    for i, e in enumerate(log):
        till = log[i + 1]["at"] if i + 1 < len(log) else t0 + 128.5; hit, cut, lost = [], [], 0
        for f in got:
            # Losses are known by the second in which a packet was sent. What was on its way when something went wrong, was sent just before.
            is_cut = e["cut"](f["a"], f["b"]); lost += 0 if is_cut else sum(n for s, n in f["lost"] if e["at"] - 1.05 <= s < till - 1.05)
            for a, b in f["gaps"]:
                if e["back"] and is_cut and a < e["at"] < (b or 1e12): cut.append((b or 1e12) - e["at"])
                # A silence belongs to what happened last before it ended, and began after it or just before.
                elif e["at"] - 0.4 <= a < till - 0.4 and not is_cut: hit.append((b or 1e12) - max(a, e["at"]))
        gone = sum(x > 1e6 for x in hit + cut); here, then = e["counts"], log[i + 1]["counts"] if i + 1 < len(log) else last
        # One that started again counts from 0.
        grown = lambda k, x: sum(max(0, then[k][n].get(x, 0) - (here[k][n].get(x, 0) if then[k][n].get(x, 0) >= here[k][n].get(x, 0) else 0)) for n in then[k])
        why = dict(to_nowhere=grown(0, "lost"), false=grown(0, "bad"), too_far=grown(0, "too_far"), refused_by_edges=grown(1, "refused"))
        out.append(dict(what=e["what"], second=round(e["at"] - t0, 1), flows=len(got), silent=len(hit), silence_s=spread([x for x in hit if x < 1e6]), cut_flows=len(cut), back_s=spread([x for x in cut if x < 1e6]), never=gone, lost=lost, why=why))
    keep("faults", dict(events=out, all=summed(got), rate=20))
    print("%-62s %8s %8s %8s %8s %8s" % ("at 20 packets a second in each of %d flows" % len(got), "silent", "half s", "most s", "never", "lost"))
    for o in out:
        s = o["back_s"] or o["silence_s"]; print("%-62s %8d %8s %8s %8d %8d" % (o["what"], o["cut_flows"] or o["silent"], s.get("p50", "-"), s.get("most", "-"), o["never"], o["lost"]), " ".join("%s %d" % (k.replace("_", " "), v) for k, v in o["why"].items() if v))

# Slow are all ways from Europe but one, and that from America to Asia: the fast way from Europe to Asia goes over America and Australia.
SLOW = [(0, 2), (0, 4), (0, 3), (1, 2)]; SLOW_MS = 400
# These four still work, and all regions hang together: from Brazil or Europe to Asia it takes four supernodes.
WHOLE = [(0, 1), (1, 3), (1, 4), (2, 4)]
def delays(slow):
    for (a, b), ms in FAR.items():
        if (a, b) in SLOW:
            for me, o in ((a, b), (b, a)): inside("r%d" % me, "tc", "qdisc", "change", "dev", "tor%d" % o, "root", "netem", "limit", "200000", "delay", "%sms" % (SLOW_MS if slow else ms), "loss", "%s%%" % FAR_LOSS)
def regions(far):
    """The shortest way between two regions with three cables at most, and how many it has."""
    d = {(a, b): (0, 0) if a == b else (far.get((min(a, b), max(a, b)), 1e9), 1) for a in range(5) for b in range(5)}; one = dict(d)
    for _ in range(2): d = {(a, b): min([d[a, b]] + [(d[a, k][0] + one[k, b][0], d[a, k][1] + 1) for k in range(5) if k not in (a, b)]) for a in range(5) for b in range(5)}
    return d
def steps_of(supers): return {s: [(l.get("steps"), l.get("over"), l.get("ms")) for l in json.loads(ask(s, "supernodes", "--json").stdout)] for s in supers}
def detours():
    flows = [(a, b) for a in EDGES for b in random.sample([b for b in EDGES if W[b]["region"] != W[a]["region"]], 10)]; out = {}
    def went(name, far, f, settle, mesh=True):
        """Something changes while 1,000 flows go on; then, when all is settled, each edge sends to each other one."""
        done = load("packets", "d_" + name, ours(), flows, settle + 2, 20, wait=False); time.sleep(2); t = time.time(); f(); took = time.time() - t; got = done(); best = regions(far); late = time.time() - 4
        # A silence that began when it changed, or after.
        gaps = [(b or 1e12) - max(a, t) for g in got for a, b in g["gaps"] if (b or 1e12) > t + 0.3]; ways = steps_of(SUPERS); said = [s for w in ways.values() for s in w]
        x = dict(silent=len(gaps), silence_s=spread([g for g in gaps if g < 1e6]), never=sum(g > 1e6 for g in gaps), lost=sum(g["sent"] - g["got"] for g in got), sent=sum(g["sent"] for g in got), took=round(took, 2), steps={str(k): sum(s[0] == k for s in said) for k in range(4)})
        if mesh:
            m = mesh_of("m_" + name, 5, 2); g = json.load(open(SIM + "/last.json")); more = sorted((at_part({int(k): v for k, v in f["took"].items()}, .5) - near_ms(f["a"]) - near_ms(f["b"]) - best[W[f["a"]]["region"], W[f["b"]]["region"]][0], f["a"], f["b"]) for f in g if f["got"] and W[f["a"]]["region"] != W[f["b"]]["region"])
            longest = [f for f in g if f["got"] and best[W[f["a"]]["region"], W[f["b"]]["region"]][1] == 3]
            x.update(mesh=m["all"], passed=m["passed"], passes_each=m["passes_each"], more_ms_p50=round(more[len(more) // 2][0], 2), more_ms_most=round(more[-1][0], 2), over_four=len(longest), over_four_silent=sum(f["got"] == 0 for f in g if best[W[f["a"]]["region"], W[f["b"]]["region"]][1] == 3), europe_asia_ms=round(st.median(at_part({int(k): v for k, v in f["took"].items()}, .5) for f in g if f["got"] and {W[f["a"]]["region"], W[f["b"]]["region"]} == {0, 2}), 1))
        out[name] = x; print("%-7s silent %d of %d flows, at most %s s, never again %d; links on a way: %s%s" % (name, x["silent"], len(got), x["silence_s"].get("most", 0), x["never"], x["steps"], "; %d ways, without answer %d, Europe to Asia %.0f ms, %.1f ms more than the best way, %.1f at most" % (x["mesh"]["ways"], x["mesh"]["silent"], x["europe_asia_ms"], x["more_ms_p50"], x["more_ms_most"]) if mesh else ""))
    went("slow", {k: SLOW_MS if k in SLOW else v for k, v in FAR.items()}, lambda: delays(True), 28)
    went("fast", FAR, lambda: delays(False), 12, False)
    went("broken", {k: v for k, v in FAR.items() if k in WHOLE}, lambda: [link(a, b, "down") for a, b in FAR if (a, b) not in WHOLE], 10)
    went("whole", FAR, lambda: [link(a, b, "up") for a, b in FAR if (a, b) not in WHOLE], 10, False)
    keep("detours", out)

def after():
    wait_for("each edge has two supernodes", has_two, EDGES, 60); wait_for("each supernode knows all edges", knows_all(19), SUPERS, 60)
    x = mesh_of("after", 5, 2); x["supers_used"] = len(used()); keys = had("keys"); x["same_address"] = all(state(n)["address"] == keys[n]["address"] for n in NODES); said(keep("after", x))

def verdict():
    m, s, q, h, b, f, a, d = map(had, ("measure", "start", "quiet", "mesh", "bulk", "faults", "after", "detours")); bad = []
    def check(what, yes, how=""): print("  %s: %s %s" % ("good " if yes else "WRONG", what, how)); bad.append(what) if not yes else None
    if not all((m, s, q, h, b, f, a, d)): raise SystemExit("not all steps have run")
    check("the small internet is as it should be", abs(m["off_ms_least"]) < 1 and m["off_ms_most"] < 3, "%s to %s ms off" % (m["off_ms_least"], m["off_ms_most"]))
    check("each edge is at a supernode of its own region, some seconds after the start", q["close"] == 100, str(q["close"])); check("in each home all found each other, and nobody else", s["neighbours_right"] == 100, str(s["neighbours_right"]))
    for what, x in (("", h), (" after all that went wrong", a)):
        check("each edge reaches each other one" + what, x["all"]["silent"] == 0 and x["all"]["ways"] == 9900, "%d ways" % x["all"]["ways"])
        # A home loses 0.02% on each side and the sea 0.01%: some 0.05% at most is not ours.
        check("no more is lost than the small internet loses" + what, x["all"]["lost_percent"] < 0.15, "%s%%" % x["all"]["lost_percent"]); check("nothing comes twice" + what, x["all"]["twice"] == 0)
        check("nothing false at a supernode, nothing in a circle" + what, x["passed"]["bad"] == 0 and x["passed"]["too_far"] == 0, str(x["passed"]))
    check("at most two supernodes on a way", 1 <= h["passes_each"] <= 2.001, str(h["passes_each"])); check("in a home packets do not leave it", h["kinds"]["in one home"]["p99"] < 5, "%s ms" % h["kinds"]["in one home"]["p99"])
    check("all 50 connections move", b["together"]["none"] == 0); check("no flow stays silent after something went wrong", all(e["never"] == 0 for e in f["events"]))
    for e in f["events"]:
        if e["what"].startswith("a supernode is stopped"): check("a supernode that stops, costs nobody a silence", e["silent"] == 0, "%d of %d flows" % (e["silent"], e["flows"]))
        if "comes" in e["what"] or "come back" in e["what"]:
            # Of each window of 8 to 14 s, what the small internet loses by itself is some 60 to 130 packets.
            check("%s, and no more is lost than always" % e["what"], e["lost"] < 200, "%d packets" % e["lost"])
        if "asia are killed" in e["what"]: check("a whole region is gone, and all go on within 4.5 s", e["silence_s"]["most"] < 4.5, "%s s" % e["silence_s"]["most"])
    # An edge that moves while packets are on their way: its old supernode sends them on, and over four that is one too many. Without a move there may be none.
    for what, x in (("slow", d["slow"]), ("broken", d["broken"])):
        check("cables %s: each edge reaches each other one" % what, x["mesh"]["silent"] == 0 and x["mesh"]["ways"] == 9900 and x["never"] == 0); check("cables %s: no more is lost than the cables lose, and nothing in a circle" % what, x["mesh"]["lost_percent"] < 0.2 and x["passed"]["too_far"] <= (x["mesh"]["sent"] / 10000 if x["passed"]["rows_in"] else 0), "%s%%, too far %d, edges that moved %d" % (x["mesh"]["lost_percent"], x["passed"]["too_far"], x["passed"]["rows_in"] // (len(SUPERS) - 1)))
        check("cables %s: ways over four supernodes work" % what, x["over_four"] > 0 and x["over_four_silent"] == 0 and x["passes_each"] <= 4, "%d ways" % x["over_four"])
    check("cables slow: the ways found are close to the best there are", d["slow"]["more_ms_most"] < 45 and d["slow"]["europe_asia_ms"] < 250, "%s ms more at most; Europe to Asia %s ms" % (d["slow"]["more_ms_most"], d["slow"]["europe_asia_ms"])); check("cables broken: all go on within 4.5 s", d["broken"]["silence_s"]["most"] < 4.5, "%s s" % d["broken"]["silence_s"]["most"])
    for n in ("slow", "fast", "whole"): check("when cables get slow, no flow is silent for longer than the slow way takes" if n == "slow" else "no flow goes silent when cables get %s again" % n, d[n]["silent"] == 0 or n == "slow" and d[n]["silence_s"]["most"] < 1, str(d[n]["silent"]))
    check("after it all, edges are close to their supernode again", a["longer"]["more_ms_p99"] < 5, "%s ms more than the shortest way" % a["longer"]["more_ms_p99"]); check("all have the address of before", a["same_address"])
    keep("verdict", dict(bad=bad)); print("all good" if not bad else "%d wrong" % len(bad)); sys.exit(bool(bad))

if __name__ == "__main__":
    steps = dict(up=up, measure=measure, start=start, quiet=quiet, mesh=mesh, bulk=bulk, faults=faults, detours=detours, after=after, verdict=verdict)
    if len(sys.argv) != 2 or sys.argv[1] not in steps: sys.exit(__doc__)
    text = open("%s/%s.txt" % (OUT, sys.argv[1]), "w")
    def print(*a, real=print, **k): real(*a, **k); real(*a, file=text, flush=True)
    try: steps[sys.argv[1]]()
    except SystemExit as e:
        if isinstance(e.code, str): print(e.code)
        raise
