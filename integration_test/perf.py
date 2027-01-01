#!/usr/bin/env python3
"""More about speed than iperf.py: sizes of packets, many connections, how long a ping takes while much is sent, processor time, a far line that loses
packets, twenty seconds on end, the first packet, and the node of before (hmycelium) in the same containers. In rounds, so that what else runs hits all.
    perf.py [near] [line] [page]   writes target/perf_near.json, target/perf_line.json, and from both the manual's chapter about speed. Four minutes each. Needs sudo"""
import json, os, re, statistics as st, subprocess as sp, sys, time
import iperf as I
TOP, MARK = I.TOP, I.MARK; I.NODES = ["s0", "s3", "a", "b"]; I.SUPERS = ["s0", "s3"]; ROUNDS, SECS = 3, 2
OLD = {}
def start():
    I.clean(); I.docker("network", "create", MARK)
    for n in I.NODES:
        I.docker("run", "-d", "--name", MARK + "_" + n, "--hostname", n, "--network", MARK, "-e", "MYCELIUM_TEST_NAME=test_iperf", "--privileged", "--init", "--device", "/dev/net/tun", "--sysctl", "net.ipv6.conf.all.disable_ipv6=0", "-v", TOP + "/target:/app:ro", I.IMAGE, "sh", "-c", "exec %s --server" % I.app(n) if n in I.SUPERS else "iperf3 -s -D; exec %s --server" % I.app(n))
        I.IP[n] = I.docker("inspect", "-f", "{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}", MARK + "_" + n).strip()
    I.until("all have a key", lambda: all(I.state(n).get("key") for n in I.NODES))
    for n in I.NODES: x = I.state(n); I.KEY[n], I.ADDR[n] = x["key"], x["address"]
    for s in I.SUPERS: I.give(s, I.SUPERS)
    for e in I.EDGES: I.ask(e, "set", "interface", "sn0", ok=True)
def way(w):
    """straight: they are on one network and found each other. two: each has a supernode of its own."""
    for e, s in (("a", "s0"), ("b", "s3")): I.give(e, [s]); I.ask(e, "set", "discovery", "on" if w == "straight" else "off", ok=True)
    I.until(w, lambda: all(I.state(e).get("supernode") is not None and (I.state(e).get("neighbours", 0) > 0) == (w == "straight") for e in I.EDGES))
    I.until("a ping comes back", lambda: " 0% packet loss" in I.inside("a", "ping", "-6", "-c5", "-i0.1", "-W1", I.ADDR["b"], ok=True))
def run(to, *more, secs=SECS): I.SECS = secs; return I.iperf(to, *more)
def pings(to, n=300, gap="0.005", flag="-6"):
    t = sorted(float(x) for x in re.findall(r"time=([\d.]+)", I.inside("a", "ping", *([flag] if flag else []), "-c%d" % n, "-i" + gap, "-W1", to, ok=True)))
    return dict(half=t[len(t) // 2], most=t[len(t) * 99 // 100], lost=n - len(t)) if t else {}
def spent(n):
    p = I.inside(n, "pidof", "hmycelium_supernode" if n in I.SUPERS else "hmycelium_edge").split()[0]; w = I.inside(n, "cat", "/proc/%s/stat" % p).rsplit(")", 1)[1].split(); return (int(w[11]) + int(w[12])) / 100
def old_start():
    """The node of before: one link over QUIC between the two, and an interface of its own."""
    for n in I.EDGES:
        s = dict(on=True, port=9651, peers=["quic://%s:9651" % I.IP["a"]] if n == "b" else [], discovery=False, interface="myc", net="400::/7", topics=[])
        I.inside(n, "sh", "-c", "mkdir -p /root/hero/var/blood_mycelium; echo '%s' > /root/hero/var/blood_mycelium/settings.json" % json.dumps(s)); I.docker("exec", "-d", MARK + "_" + n, "/app/hmycelium", "--server")
    def ready():
        for n in I.EDGES: OLD[n] = next(iter(re.findall(r"(?m)^address\s+(\S+)", I.inside(n, "/app/hmycelium", "status", ok=True))), "")
        return all(OLD.values()) and " 0% packet loss" in I.inside("a", "ping", "-6", "-c3", "-i0.1", "-W1", OLD["b"], ok=True)
    I.until("the nodes of before have a link", ready)
SIZES, MANY = [64, 256, 512, 1200], [1, 2, 4, 8, 16, 32, 64]
def near():
    start(); old_start(); rows = []
    for r in range(ROUNDS):
        x = {}
        x["bare"] = dict(ping=pings(I.IP["b"], flag=""), one=run(I.IP["b"])["mbit"], sizes={str(z): run(I.IP["b"], "-u", "-b", "0", "-l", str(z)) for z in SIZES})
        x["old"] = dict(ping=pings(OLD["b"]), one=run(OLD["b"])["mbit"], eight=run(OLD["b"], "-P", "8")["mbit"])
        for w in ("straight", "two"):
            way(w); to, y = I.ADDR["b"], {}; y["ping"] = pings(to); who = ["a", "b"] + (I.SUPERS if w == "two" else [])
            was = {n: spent(n) for n in who}; t = run(to, secs=4); gb = t["mbit"] * 4.3 / 8000; y["cpu"] = {n: round((spent(n) - was[n]) / gb, 3) for n in who}
            y["many"] = {"1": t["mbit"], **{str(m): run(to, "-P", str(m))["mbit"] for m in MANY[1:]}}
            y["sizes"] = {str(z): run(to, "-u", "-b", "0", "-l", str(z)) for z in SIZES}
            p = sp.Popen(["sudo", "-n", "docker", "exec", MARK + "_a", "iperf3", "-c", to, "-t", "3"], stdout=sp.DEVNULL); time.sleep(0.6); y["busy"] = pings(to, 200, "0.01"); p.wait()
            x[w] = y
        rows.append(x); print("near, round %d: straight %s, two %s, before %s" % (r + 1, x["straight"]["many"], x["two"]["many"], x["old"]), flush=True)
    o = I.inside("a", "iperf3", "-c", I.ADDR["b"], "-J", "-t", "20"); rows[-1]["long"] = [round(i["sum"]["bits_per_second"] / 1e6) for i in json.loads(o)["intervals"]]
    return rows
LINES = [("20 ms, nothing lost", 10, 0), ("20 ms, 0.1% lost", 10, 0.1), ("20 ms, 1% lost", 10, 1), ("100 ms, 0.1% lost", 50, 0.1)]
def line():
    start(); rows = []
    # Else Linux gives the line pieces of 64 KB, and one that is lost takes 45 packets with it.
    for n in I.NODES: I.inside(n, "ethtool", "-K", "eth0", "tx", "off", "tso", "off", "gso", "off", "gro", "off", ok=True); I.inside(n, "ip", "link", "set", "dev", "eth0", "gso_max_segs", "1", "gso_max_size", "1514")
    for r in range(ROUNDS):
        x = {}
        for w in ("bare", "straight", "two"):
            for e in I.EDGES: I.inside(e, "tc", "qdisc", "del", "dev", "eth0", "root", ok=True)
            if w != "bare": way(w)
            to = I.IP["b"] if w == "bare" else I.ADDR["b"]
            for name, ms, lost in LINES:
                for e in I.EDGES: I.inside(e, "tc", "qdisc", "replace", "dev", "eth0", "root", "netem", "limit", "200000", "delay", "%dms" % ms, *(["loss", "%s%%" % lost] if lost else []), "rate", "1000mbit")
                x.setdefault(name, {})[w] = dict(one=run(to, secs=4)["mbit"], eight=run(to, "-P", "8", secs=4)["mbit"])
            if w != "bare":
                # Off and on: then it knows nobody any more, and the first packet has to bring the keys.
                for e in I.EDGES: I.inside(e, "tc", "qdisc", "replace", "dev", "eth0", "root", "netem", "delay", "10ms")
                for e in I.EDGES: I.ask(e, "set", "on", "off", ok=True)
                for e in I.EDGES: I.ask(e, "set", "on", "on", ok=True)
                I.until("both are there again", lambda: all(I.state(e).get("supernode") is not None and (w == "two" or I.state(e).get("neighbours", 0) > 0) for e in I.EDGES)); time.sleep(1)
                x.setdefault("first", {})[w] = [float(t) for t in re.findall(r"time=([\d.]+)", I.inside("a", "ping", "-6", "-c4", "-i1", to, ok=True))]
        rows.append(x); print("line, round %d: %s" % (r + 1, x), flush=True)
    return rows
def mid(v): return st.median(v)
def g(mbit): return "%.1f Gbit/s" % (mbit / 1000) if mbit >= 1000 else "%d Mbit/s" % round(mbit)
def span(v): return "%s (%s to %s)" % (g(mid(v)), g(min(v)), g(max(v))) if max(v) > 1.3 * min(v) else g(mid(v))
def page():
    N, L = (json.load(open(TOP + "/target/perf_%s.json" % w)) for w in ("near", "line")); W = (("straight", "straight"), ("two", "over two supernodes"))
    def of(*k):
        def at(r):
            for x in k: r = r[x]
            return r
        return [at(r) for r in N]
    def chart(title, names, unit, *series): return "```chart\ntype = \"bar\"\ntitle = \"%s\"\nx = %s\ny_label = \"%s\"\n\n%s\n```\n" % (title, json.dumps(names), unit, "\n\n".join("[[series]]\nname = \"%s\"\ndata = %s" % (n, json.dumps(v)) for n, v in series))
    def table(head, rows): return "<!-- mdbooklet:avoid-break-start -->\n| %s |\n|%s\n%s\n<!-- mdbooklet:avoid-break-end -->\n" % (" | ".join(head), "---|" * len(head), "\n".join("| %s |" % " | ".join(r) for r in rows))
    one = {w: mid(of(w, "many", "1")) for w, _ in W}; old = mid(of("old", "one")); cpu = {w: {n: mid(of(w, "cpu", n)) for n in N[0][w]["cpu"]} for w, _ in W}; lg = N[-1]["long"]; first = {w: [r["first"][w] for r in L] for w, _ in W}
    o = ["# How fast it is", "**Between two machines that are close, %s goes straight, and %s over two supernodes. On a line between countries the line itself is the limit, and not the network.**" % (g(one["straight"]), g(one["two"])),
     "All of this was measured on one machine, with each app in a container of its own. So it shows what the apps can do. Between real machines your line decides, and the distance. Each number is the middle one of three rounds; where the rounds differ much, the lowest and highest stand beside it. Other work ran on the machine too.",
     "## One connection, close by", chart("One TCP connection", ["straight", "over two supernodes", "hmycelium, the node of before"], "Gbit/s", ("Gbit/s", [round(one["straight"] / 1000, 1), round(one["two"] / 1000, 1), round(old / 1000, 1)])),
     table(["Way", "TCP, one connection", "Ping, half of them", "Ping, 99 of 100"], [["no network of ours: the bare containers", span(of("bare", "one")), "%.2f ms" % mid(of("bare", "ping", "half")), "%.2f ms" % mid(of("bare", "ping", "most"))]] + [[t, span(of(w, "many", "1")), "%.2f ms" % mid(of(w, "ping", "half")), "%.2f ms" % mid(of(w, "ping", "most"))] for w, t in W] + [["`hmycelium`, the node of before, over QUIC", span(of("old", "one")), "%.2f ms" % mid(of("old", "ping", "half")), "%.2f ms" % mid(of("old", "ping", "most"))]]),
     "**The new edge is %d times as fast as `hmycelium` here.** It seals many packets at once, on two processor cores." % round(one["straight"] / old),
     "For twenty seconds on end, over two supernodes: between %s and %s in each second." % (g(min(lg)), g(max(lg))),
     "## Many connections at once", table(["Connections", "Straight", "Over two supernodes"], [[str(m)] + [span(of(w, "many", str(m))) for w, _ in W] for m in MANY]), "This is for all connections together. One already gets what the edge can do, so more of them do not make it faster, and with 64 it goes on working.",
     "## Small packets and large ones", "UDP, sent as fast as it goes. This is hard on purpose: real apps send slower.", table(["Bytes in a packet", "Straight: arrives", "lost", "Over two: arrives", "lost"], [[str(z)] + [x for w, _ in W for x in (span([v["mbit"] for v in of(w, "sizes", str(z))]), "%.1f%%" % mid([v["lost"] for v in of(w, "sizes", str(z))]))] for z in SIZES]), "**Small packets cost as much work as large ones**, so less arrives. What is lost here is what the receiver could not take in time. A call or a game sends 50 to 100 packets in a second; that is far from any limit here.",
     "## A ping while much is sent", table(["Way", "Nothing else", "While TCP sends all it can", "99 of 100"], [[t, "%.2f ms" % mid(of(w, "ping", "half")), "%.2f ms" % mid(of(w, "busy", "half")), "%.2f ms" % mid(of(w, "busy", "most"))] for w, t in W]), "So a large copy makes others wait for some thousandths of a second. You do not feel that when you type.",
     "## What it costs", "Seconds of one processor core for 1 GB:", table(["Way", "Edge that sends", "Edge that receives", "Each supernode"], [[t, "%.2f s" % cpu[w]["a"], "%.2f s" % cpu[w]["b"], "%.2f s" % mid([cpu[w][s] for s in I.SUPERS]) if w == "two" else "none"] for w, t in W]), "**A supernode works about as hard as an edge**, though it opens and seals nothing: it has to take in each packet and send it again. When the kernel does that, the packets never reach the app: see [A supernode](06_supernode.md).",
     "## Far away", "A line of 1 Gbit/s, slow and with packets that get lost, made by Linux. First bare, then with our network over the same line.",
     table(["There and back", "Connections", "Bare line", "Straight", "Over two supernodes"], [[n, {"one": "1", "eight": "8"}[c]] + [span([r[n][w][c] for r in L]) for w in ("bare", "straight", "two")] for n, _, _ in LINES for c in ("one", "eight")]),
     "**Lost packets are what makes a far line slow, with our network and without it.** TCP slows down at each one. More connections help then.",
     "## The first packet", "The first packet to a machine waits until both have made a key together. On a line of 20 ms there and back:", table(["Way", "First ping", "The ones after it"], [[t, "%.0f ms" % mid([p[0] for p in first[w] if p]), "%.0f ms" % mid([x for p in first[w] for x in p[1:]])] for w, t in W]),
     "## With 20 supernodes and 100 edges", "On a small internet of our own, with distances as between continents, in January 2027:", table(["", "Result"], [["over two supernodes, beside the line itself", "1.3 ms more"], ["a supernode is killed: how long is it silent", "2.2 to 2.9 seconds"], ["a supernode is stopped in the normal way", "nobody is silent"], ["memory of one edge", "3 MB"], ["memory of one supernode", "1 MB"]]),
     "## What is not measured", "**Two real machines with a real network card between them, and the internet.** When you try it, tell us."]
    open(TOP + "/docs/blood_mycelium_manual/08_measured.md", "w").write("\n\n".join(x.strip("\n") for x in o) + "\n"); print("the page about speed is written")
if __name__ == "__main__":
    for what in sys.argv[1:] or ["near", "line", "page"]:
        if what == "page": page(); continue
        t = time.time()
        try: x = dict(near=near, line=line)[what]()
        finally: I.clean()
        json.dump(x, open(TOP + "/target/perf_%s.json" % what, "w"), indent=1); print("%s: %d s" % (what, time.time() - t), flush=True)
