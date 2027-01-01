#!/usr/bin/env python3
"""iperf3 over the tun interface, between two edges that are each in a container: TCP and UDP, straight and over one to four supernodes, which are in
containers too. First without our network, then with packets passed on by the app, then by the kernel (XDP). Needs sudo for Docker. All it makes has
test_mycelium_iperf in its name, and is removed.
    iperf.py            writes target/iperf.json and docs/blood_mycelium_research/10_iperf.md. Three minutes"""
import json, os, re, subprocess as sp, time
TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); MARK = "test_mycelium_iperf"; IMAGE = "localhost/" + MARK + ":1"; SECS = 2; OWN_CORE = os.environ.get("OWN_CORE", "1") == "1"
SUPERS, EDGES = ["s0", "s1", "s2", "s3"], ["a", "b"]; NODES = SUPERS + EDGES; KEY, ADDR, IP = {}, {}, {}; bad = []
def sh(c, ok=False, give=None):
    r = sp.run(c, capture_output=True, text=True, input=give)
    if r.returncode and not ok: raise SystemExit("%s\n%s%s" % (" ".join(c), r.stdout[-2000:], r.stderr[-2000:]))
    return r.stdout
def docker(*c, **k): return sh(["sudo", "-n", "docker"] + list(c), **k)
def inside(n, *c, **k): return docker("exec", MARK + "_" + n, *c, **k)
def app(n): return "/app/hmycelium_" + ("supernode" if n in SUPERS else "edge")
def ask(n, *w, **k): return inside(n, app(n), *w, **k)
def state(n, what="status"):
    try: return json.loads(ask(n, what, "--json", ok=True))
    except ValueError: return {}
def until(what, f, secs=30):
    t = time.time()
    while time.time() - t < secs:
        if f(): return
        time.sleep(0.2)
    raise SystemExit("WRONG: not %s within %d s\n%s" % (what, secs, "\n".join("%s: %s" % (n, state(n)) for n in NODES)))
def clean():
    for n in NODES: docker("rm", "-f", MARK + "_" + n, ok=True)
    docker("network", "rm", MARK, ok=True)
def give(n, supers):
    inside_list = "".join("%d %s %s:9660 test\n" % (int(s[1:]), KEY[s], IP[s]) for s in supers)
    docker("exec", "-i", MARK + "_" + n, "sh", "-c", "cat > /root/list", give=inside_list); ask(n, "supernodes", "/root/list", ok=True)
def passed():
    x = [state(s, "traffic") for s in SUPERS]; return sum(t.get("by_program", 0) for t in x), sum(t.get("by_kernel", 0) for t in x)
def overrun():
    """Packets that came out of the tun interface of b, and that iperf3 was too late to take. UDP over IPv6 is only iperf3 here: the edge itself uses IPv4."""
    return int(re.search(r"Udp6RcvbufErrors\s+(\d+)", inside("b", "cat", "/proc/net/snmp6")).group(1))
def iperf(to, *more):
    """Mbit/s that arrived, and what was lost in % (UDP) or sent again (TCP)."""
    late = overrun() if "-u" in more else 0
    o = inside("a", "iperf3", "-c", to, "-J", "-t", str(SECS), "-O", "0.3" if "-u" not in more else "0", *more, ok=True)
    try: e = json.loads(o)["end"]
    except (ValueError, KeyError): return dict(mbit=0, error=o[-300:])
    if "-u" in more: s = e.get("sum_received") or e["sum"]; u = e["sum"]; return dict(mbit=round(u["bits_per_second"] * (1 - u["lost_percent"] / 100) / 1e6, 1), lost=round(u["lost_percent"], 3), jitter_ms=round(u["jitter_ms"], 3), too_late=overrun() - late, lost_packets=u["lost_packets"], packets=u["packets"])
    return dict(mbit=round((e["sum_received"]["bits_per_second"] + e.get("sum_received_bidir_reverse", {}).get("bits_per_second", 0)) / 1e6, 1), again=e["sum_sent"].get("retransmits", 0))
TESTS = [("TCP, one connection", []), ("TCP, eight connections", ["-P", "8"]), ("TCP, both ways at once", ["--bidir"]),
         ("UDP, 200 Mbit/s", ["-u", "-b", "200M", "-l", "1200"]), ("UDP, small packets, 50 Mbit/s", ["-u", "-b", "50M", "-l", "200"]), ("UDP, as fast as it goes", ["-u", "-b", "0", "-l", "1200"])]
def row(to): return {what: iperf(to, *more) for what, more in TESTS}
# How many supernodes on the way: the home of a, the home of b, and which supernodes do not reach each other.
WAYS = {"one": ("s0", "s0", []), "two": ("s0", "s3", []), "three": ("s0", "s3", [("s0", "s3")]), "four": ("s0", "s3", [("s0", "s3"), ("s0", "s2"), ("s1", "s3")])}
COUNT = dict(straight=0, one=1, two=2, three=3, four=4)
def block(pairs, how):
    for x, y in pairs: inside(x, "ip", "route", how, "blackhole", IP[y]); inside(y, "ip", "route", how, "blackhole", IP[x])
def one(fast):
    out, cable = {}, None; who = "kernel" if fast else "app"; clean()
    docker("network", "create", MARK)
    for n in NODES:
        docker("run", "-d", "--name", MARK + "_" + n, "--hostname", n, "--network", MARK, "-e", "MYCELIUM_TEST_NAME=test_iperf", "--privileged", "--init", "--device", "/dev/net/tun", "-v", TOP + "/target:/app:ro", IMAGE, "sh", "-c", "exec %s --server" % app(n) if n in SUPERS else "iperf3 -s -D; exec %s --server" % app(n))
        IP[n] = docker("inspect", "-f", "{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}", MARK + "_" + n).strip()
    try:
        if fast:
            # Docker's end of each cable of a supernode: see `cable` in the manual.
            ends = {int(l.split(":")[0]): l.split(":")[1].split("@")[0].strip() for l in sh(["ip", "-o", "link"]).splitlines()}
            cable = sp.Popen(["sudo", "-n", TOP + "/target/hmycelium_supernode", "cable", ",".join(ends[int(inside(s, "cat", "/sys/class/net/eth0/iflink"))] for s in SUPERS)], stdin=sp.DEVNULL, stdout=sp.PIPE, stderr=sp.STDOUT, text=True)
            said = cable.stdout.readline().strip()
            if said != "ready": raise SystemExit("cable: " + said)
        until("all have a key", lambda: all(state(n).get("key") for n in NODES))
        for n in NODES: x = state(n); KEY[n], ADDR[n] = x["key"], x["address"] if n in EDGES else ""
        for s in SUPERS:
            if fast: ask(s, "set", "fast", "eth0", ok=True)
            give(s, SUPERS)
        if fast: until("the kernel passes packets on", lambda: all(f["on"] for p in SUPERS for f in state(p).get("fast") or [dict(on=False)]))
        if fast and OWN_CORE:
            # On a virtual cable the kernel passes on with the processor of who sent: give that work a thread of its own, as if it were another machine.
            for p in SUPERS: inside(p, "sh", "-c", "echo 1 > /sys/class/net/eth0/threaded"); sh(["sudo", "-n", "tee", "/sys/class/net/%s/threaded" % ends[int(inside(p, "cat", "/sys/class/net/eth0/iflink"))]], give="1")
        for e in EDGES: ask(e, "set", "interface", "sn0", ok=True); give(e, ["s0"])
        if not fast:
            out["bare"] = row(IP["b"])
            until("the two found each other", lambda: state("a").get("neighbours") == 1 and state("b").get("neighbours") == 1)
            before = passed(); out["straight"] = row(ADDR["b"]); time.sleep(0.6); after = passed()
            if sum(after) - sum(before) > 100: bad.append("straight: supernodes passed on %d" % (sum(after) - sum(before)))
        for e in EDGES: ask(e, "set", "discovery", "off", ok=True)
        for way, (x, y, broken) in WAYS.items():
            give("a", [x]); give("b", [y]); block(broken, "add")
            until("home %s and %s" % (x, y), lambda: state("a").get("supernode") == int(x[1:]) and state("b").get("supernode") == int(y[1:]))
            want = COUNT[way] - 1
            if want: until("a way of %d steps, there and back" % want, lambda: all(next((l["steps"] for l in json.loads(ask(p, "supernodes", "--json")) if l["number"] == int(q[1:])), 0) == want for p, q in ((x, y), (y, x))))
            until("a ping comes back", lambda: " 0% packet loss" in inside("a", "ping", "-6", "-c3", "-i0.1", "-W1", ADDR["b"], ok=True))
            t = re.search(r"= [\d.]+/([\d.]+)/", inside("a", "ping", "-6", "-q", "-c200", "-i0.005", ADDR["b"])); time.sleep(0.6); before = passed()
            inside("a", "ping", "-6", "-q", "-c100", "-i0.01", ADDR["b"]); time.sleep(0.6); mid = passed(); steps = (sum(mid) - sum(before)) / 200
            if abs(steps - COUNT[way]) > 0.15: bad.append("%s: %.2f supernodes on a way" % (way, steps))
            r = row(ADDR["b"]); time.sleep(0.6); after = passed(); r["passed"] = dict(app=after[0] - mid[0], kernel=after[1] - mid[1]); r["ping_ms"] = float(t.group(1)); out[way] = r
            if fast and r["passed"]["app"] > r["passed"]["kernel"] / 100: bad.append("%s: not the kernel but the app passed on %s" % (way, r["passed"]))
            block(broken, "del")
        for way, r in out.items():
            print("== %s, %s%s" % (way, who, ", ping %.2f ms, passed on %s" % (r["ping_ms"], r["passed"]) if "ping_ms" in r else ""))
            for what, _ in TESTS:
                print("   %-30s %9s Mbit/s  %s" % (what, r[what]["mbit"], {k: v for k, v in r[what].items() if k != "mbit"}), flush=True)
                if not r[what]["mbit"]: bad.append("%s, %s, %s: nothing came" % (who, way, what))
                if what.startswith("UDP") and "fast" not in what and r[what].get("packets", 0) and 100 * (r[what]["lost_packets"] - r[what]["too_late"]) / r[what]["packets"] > (1 if way != "bare" else 101): bad.append("%s, %s, %s: %s lost in our network" % (who, way, what, r[what]))
    finally:
        if cable: sh(["sudo", "-n", "pkill", "-INT", "-f", "hmycelium_supernode cable veth"], ok=True); cable.wait(10)
        clean()
    return out
def page(x):
    a, k = x["app"], x["kernel"]; cols = [("Without it", a["bare"]), ("Straight", a["straight"])] + [(w.capitalize(), w) for w in WAYS]
    f = lambda c, u: "{:,.0f}".format(c["mbit"]) + (" (%s%% lost)" % c["lost"] if u and c.get("lost", 0) >= 0.01 else "")
    def table(y): return "| Mbit/s that arrived | " + " | ".join(c for c, _ in cols) + " |\n|---" * 1 + "|---" * len(cols) + "|\n" + "\n".join("| %s | %s |" % (t, " | ".join(f((y[c] if isinstance(c, str) else c)[t], t.startswith("UDP")) for _, c in cols)) for t, _ in TESTS) + "\n"
    chart = lambda t: "```chart\ntype   = \"bar\"\ntitle  = \"%s, Mbit/s (higher is better)\"\nheight = 300\nx      = %s\n\n[[series]]\nname = \"passed on by the app\"\ndata = %s\n\n[[series]]\nname = \"passed on by the kernel\"\ndata = %s\n```\n" % (t, json.dumps(["%s supernode%s" % (w, "" if w == "one" else "s") for w in WAYS]), json.dumps([a[w][t]["mbit"] for w in WAYS]), json.dumps([k[w][t]["mbit"] for w in WAYS]))
    ours = [r for y in (a, k) for w, r in y.items() if w != "bare"]; late, gone = (sum(r[TESTS[3][0]][f] for r in ours) for f in ("too_late", "lost_packets"))
    small = max(100 * (r[TESTS[4][0]]["lost_packets"] - r[TESTS[4][0]]["too_late"]) / r[TESTS[4][0]]["packets"] for r in ours)
    open(TOP + "/docs/blood_mycelium_research/10_iperf.md", "w").write(f"""# iperf3 over the interface

**Two edges, each in a container, with `iperf3` over their tun interface: TCP and UDP, straight and over one to four supernodes.** Written by `make test-iperf` on {time.strftime("%-d %B %Y")}.

Four supernodes and two edges, six containers on one Docker network. All share one machine and its processors, and the network between them has no limit. So these numbers say what the processor can do, not what an internet line gives. Only the edges have a tun interface.

For three and four supernodes some of them cannot reach each other, and the way over the others is found by itself.

## Passed on by the app

{table(a)}
## Passed on by the kernel (XDP)

{table(k)}
{chart(TESTS[0][0])}
{chart(TESTS[1][0])}
| Ping there and back | {" | ".join(w.capitalize() for w in WAYS)} |
|---|---|---|---|---|
| By the app | {" | ".join("%.2f ms" % a[w]["ping_ms"] for w in WAYS)} |
| By the kernel | {" | ".join("%.2f ms" % k[w]["ping_ms"] for w in WAYS)} |

- **Without it** is the Docker network alone, with large packets that Linux never cuts. **Straight** is two edges that found each other on the same network.
- **As fast as it goes** sends more than can be handled, so much is lost: that is the test. What counts is what arrived.
- **The kernel's work has threads of its own here.** On virtual cables Linux else does it with the processor of who sends, and then the sender is slower. A real supernode is another machine.
- **Here the app is often faster than the kernel, and that says little about real machines.** Between containers Linux hands over up to 64 packets as one piece, and the app passes them on so. XDP sees each packet alone, as it is on a real cable, and the edge that gets them too.
- **The edge is the limit**, also without a supernode between them: two threads seal and open packets, and one does all else. Packets go through Linux in pieces of up to 64, on the interface and on the network; each is still sealed by itself.
- **Lost** counts what `iperf3` did not get, also what came out of the interface and what it was too late to take. At 200 Mbit/s that was {late} of {gone} lost packets in this run; with small packets our network lost at most {small:.1f}% itself.
- Each test takes {SECS} seconds. Other work runs on this machine, and from run to run a number can differ by a third or more.
""")
if __name__ == "__main__":
    t = time.time()
    if not docker("image", "ls", "-q", IMAGE).strip():
        docker("build", "-t", IMAGE, "-", give="FROM localhost/test_mycelium_sim:1\nRUN apt-get update -q && DEBIAN_FRONTEND=noninteractive apt-get install -qy --no-install-recommends iperf3 iputils-ping\n")
    x = dict(app=one(False), kernel=one(True)); json.dump(x, open(TOP + "/target/iperf.json", "w"), indent=1)
    if bad: raise SystemExit("WRONG:\n" + "\n".join(bad))
    page(x); print("all good, in %d s; written: docs/blood_mycelium_research/10_iperf.md" % (time.time() - t))
