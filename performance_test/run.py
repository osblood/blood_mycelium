#!/usr/bin/env python3
"""How fast two nodes are together: run.py [near|wide|far] [ROUNDS] [quic]. It writes target/performance_WHAT.json and shows a table.

Each node runs in a box of its own (Podman of this user, no way out), with an interface. Four setups, in turns, there and
back, so that what else runs on this machine hits all of them:
  blood  two nodes of blood_mycelium        rust  two nodes of mycelium_server
  mixed  blood_mycelium sends to a Rust one  bare  the same two boxes, without any node between
With `quic` the links are over QUIC and not TCP, and there is a fifth one: in `mixed` the Rust node dials, in `back` ours does.
Node, other node, sender and receiver each have a processor core of their own. With `wide` each node has three. With `far` the
network between the boxes takes 20 ms there and back, and loses one packet of a thousand each way.
The boxes are kept for the next time, and only stopped. First: make release. The Rust program is taken from ~/hero/bin."""
import fcntl
import json, os, shutil, statistics as st, subprocess as sp, sys, time

here = os.path.dirname(os.path.abspath(__file__))
target = os.path.join(here, "..", "target")
NAME = "test_blood_mycelium_perf"
WHAT, ROUNDS = sys.argv[1] if len(sys.argv) > 1 else "near", int(sys.argv[2]) if len(sys.argv) > 2 else 3
QUIC = sys.argv[3:] == ["quic"]
if WHAT not in ("near", "wide", "far"): sys.exit(__doc__)
alone = open(os.path.join(target, "performance.lock"), "w")
try: fcntl.flock(alone, fcntl.LOCK_EX | fcntl.LOCK_NB)
except OSError: sys.exit("it runs already")
IMAGE = "localhost/test_communicator_box:1"
# Both threads of a core (of 8): node 1, node 2, sender, receiver.
CORES = ["1-3,9-11", "4-6,12-14", "7,15", "0,8"] if WHAT == "wide" else ["1,9", "2,10", "3,11", "4,12"]
KIND = {"b1": "blood", "b2": "blood", "r1": "rust", "r2": "rust", "m1": "blood", "m2": "rust"}
PAIRS = {"blood": ("b1", "b2"), "rust": ("r1", "r2"), "mixed": ("m1", "m2"), "bare": ("b1", "b2")}
if QUIC: KIND |= {"n1": "rust", "n2": "blood"}; PAIRS["back"] = ("n1", "n2")

def podman(*a, check=True): return sp.run(["podman", *a], check=check, text=True, capture_output=True).stdout.strip()
def box(w): return f"{NAME}_{w}"
def inside(w, *a, check=True): return podman("exec", "--user", "root", "--env", "HOME=/root", box(w), *a, check=check)
def later(w, script): podman("exec", "-d", "--user", "root", "--env", "HOME=/root", box(w), "bash", "-c", script)

def prepare():
    # Those of a run that was broken off may still be on, and hold the programs.
    sp.run(["podman", "stop", "-i", "-t", "1", *[box(w) for w in KIND]], capture_output=True)
    shutil.copy(os.path.expanduser("~/hero/bin/mycelium_server"), target)
    sp.run(["cc", "-O2", "-pthread", f"{here}/flow.c", "-o", f"{target}/flow"], check=True)
    if NAME not in podman("network", "ls", "--format", "{{.Name}}").split(): podman("network", "create", "--internal", "--ipv6", NAME)
    known = podman("ps", "-a", "--format", "{{.Names}}").split()
    for w in KIND:
        if box(w) in known: podman("start", box(w))
        else:
            podman("run", "-d", "--name", box(w), "--network", NAME, "--user", "root", "--device", "/dev/net/tun", "--cap-add", "NET_ADMIN",
                   "--sysctl", "net.ipv6.conf.all.disable_ipv6=0", "-v", f"{os.path.abspath(target)}:/opt/t:ro", IMAGE, "sleep", "infinity")
    at = {w: podman("inspect", "-f", "{{range .NetworkSettings.Networks}}{{.IPAddress}} {{.GlobalIPv6Address}}{{end}}", box(w)).split() for w in KIND}
    for a, b in {PAIRS[p] for p in PAIRS}:
        for w, other, cores in ((a, None, CORES[0]), (b, a, CORES[1])):
            peer = f"{'quic' if QUIC else 'tcp'}://{at[other][0]}:9651" if other else ""
            if KIND[w] == "blood":
                s = json.dumps({"on": True, "port": 9651, "peers": [peer] if peer else [], "discovery": False, "interface": "myc", "net": "400::/7", "topics": []})
                later(w, f"mkdir -p /root/hero/var/blood_mycelium; echo '{s}' > /root/hero/var/blood_mycelium/settings.json; echo $$ > /run/node; exec taskset -c {cores} /opt/t/hmycelium --server > /run/log 2>&1")
            else:
                later(w, f"mkdir -p /root/state; rm -f /root/state/peers.toml; echo 'peer_discovery_mode = \"disabled\"' > /root/state/config.toml; echo $$ > /run/node; exec taskset -c {cores} /opt/t/mycelium_server --tun myc --state-dir /root/state {'--peer ' + peer if peer else ''} > /run/log 2>&1")
        later(b, f"exec taskset -c {CORES[3]} /opt/t/flow serve")
    # After a start of the box its network is new, so there is no delay from the last time.
    if WHAT == "far":
        for w in KIND: inside(w, "tc", "qdisc", "add", "dev", "eth0", "root", "netem", "delay", "10ms", "loss", "0.1%", "limit", "100000")
    ip = {}
    for w in KIND:
        for _ in range(100):
            got = [x for x in inside(w, "ip", "-o", "-6", "addr", "show", "dev", "myc", check=False).split() if "/" in x and x[0] in "45"]
            if got: ip[w] = got[0].split("/")[0]; break
            time.sleep(0.1)
        else: sys.exit(f"{w} has no interface:\n{inside(w, 'tail', '-n', '15', '/run/log', check=False)}")
    return at, ip

def used(w):  # seconds of processor time, and MB of memory
    f = inside(w, "bash", "-c", "p=$(cat /run/node); cat /proc/$p/stat; grep VmRSS /proc/$p/status").rsplit(")", 1)[1].split()
    return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK"), int(f[-2]) / 1024

def flow(w, *a): return [float(x) for x in inside(w, "taskset", "-c", CORES[2], "/opt/t/flow", *map(str, a)).split()]

def bulk(p, to, secs, streams):
    """Mbit/s, and the processor time of both nodes for a GB."""
    a, b = PAIRS[p]
    before = [used(w)[0] for w in (a, b)]
    rate = flow(a, "bulk", to, secs, streams)[0]
    return rate, [(used(w)[0] - x) / (rate * secs / 8000) for w, x in zip((a, b), before)]

def talk(p):
    """Messages, by the command line inside the box: only blood_mycelium has this one."""
    a, b = PAIRS[p]
    key = next(l.split()[1] for l in inside(b, "/opt/t/hmycelium", "status", check=False).splitlines() if l.startswith("key"))
    took = lambda size: float(inside(a, "/opt/t/hmycelium", "ping", key, str(size)).split()[-2])
    return st.median(took(64) for _ in range(5)) * 1000, 2 * 16777216 * 8 / 1000 / min(took(16777216) for _ in range(2))

def measure(p, to):
    a, b = PAIRS[p]
    out, far = {}, WHAT == "far"
    out["tcp"], cpu = bulk(p, to, 4 if far else 2, 1)
    if p != "bare": out["cpu_out"], out["cpu_in"] = cpu
    out["tcp8"], _ = bulk(p, to, 3 if far else 2, 8)
    _, out["p50"], _, out["p99"], _ = flow(a, "turns", to, 1)
    load = sp.Popen(["podman", "exec", "--user", "root", box(a), "taskset", "-c", CORES[2], "/opt/t/flow", "bulk", to, "2.2", "1"], stdout=sp.DEVNULL)
    time.sleep(0.5)
    _, out["busy50"], _, out["busy99"], _ = flow(a, "turns", to, 1)
    load.wait()
    if not far: out["sent"], out["packets"] = flow(a, "small", to, 1, 64)
    if p == "blood": out["ask"], out["large"] = talk(p)
    if p != "bare": out["mem"] = max(used(w)[1] for w in (a, b))
    return out

ROWS = [("tcp", "TCP, one stream", "Mbit/s"), ("tcp8", "TCP, eight streams", "Mbit/s"), ("packets", "UDP of 64 bytes, received", "packets/s"), ("sent", "the same, sent", "packets/s"), ("p50", "64 bytes there and back, median", "µs"),
        ("p99", "the same, 99%", "µs"), ("busy50", "while TCP runs, median", "µs"), ("busy99", "the same, 99%", "µs"), ("ask", "message of 64 bytes, there and back", "µs"), ("large", "messages of 16 MiB, both ways together", "Mbit/s"), ("cpu_out", "processor time per GB, sending node", "s"),
        ("cpu_in", "processor time per GB, receiving node", "s"), ("mem", "memory of a node, afterwards", "MB")]

at, ip = prepare()
try:
    to = {p: ip[PAIRS[p][1]] for p in PAIRS}
    to["bare"] = at["b2"][1]
    for p in PAIRS:
        for _ in range(100):
            if sp.run(["podman", "exec", "--user", "root", box(PAIRS[p][0]), "timeout", "1", "/opt/t/flow", "turns", to[p], "0.05"], capture_output=True).returncode == 0: break
            time.sleep(0.2)
        else: sys.exit(f"{p}: no way to {to[p]}")
    # The links have to be what they are said to be: no other kind may carry the packets.
    for p in PAIRS:
        a, b = PAIRS[p]
        n = inside(a, "bash", "-c", "ss -Htn state established '( sport = :9651 or dport = :9651 )' | wc -l").strip()
        if (n == "0") != QUIC: sys.exit(f"{p}: {n} links over TCP")
    got = {p: [] for p in PAIRS}
    for r in range(ROUNDS):
        for p in list(PAIRS) if r % 2 == 0 else reversed(PAIRS): got[p].append(measure(p, to[p]))
finally:
    podman("stop", "-t", "1", *[box(w) for w in KIND], check=False)
json.dump({"rounds": ROUNDS, "load": os.getloadavg(), "at": time.strftime("%Y-%m-%d %H:%M"), "got": got}, open(f"{target}/performance{'_wide' if WHAT == "wide" else ''}{'_quic' if QUIC else ''}.json", "w"), indent=1)
num = lambda x: f"{x:,.0f}" if x >= 100 else f"{x:.3g}"
print(f"Median of {ROUNDS} rounds, lowest and highest in brackets. Load of the machine: {os.getloadavg()[0]:.0f}\n")
print("| | " + " | ".join(PAIRS) + " |\n|---|" + "---|" * len(PAIRS))
for key, name, unit in ROWS:
    if not any(key in x for p in PAIRS for x in got[p]): continue
    cells = []
    for p in PAIRS:
        v = sorted(x[key] for x in got[p] if key in x)
        cells.append(f"{num(st.median(v))} ({num(v[0])}–{num(v[-1])})" if v else "-")
    print(f"| {name}, {unit} | " + " | ".join(cells) + " |")
