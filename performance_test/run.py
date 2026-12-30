#!/usr/bin/env python3
"""How fast two nodes are together: run.py [ROUNDS] [wide]. It writes target/performance[_wide].json and shows a table.

Each node runs in a box of its own (Podman of this user, no way out), with an interface. Four setups, in turns, there and
back, so that what else runs on this machine hits all of them:
  blood  two nodes of blood_mycelium        rust  two nodes of mycelium_server
  mixed  blood_mycelium sends to a Rust one  bare  the same two boxes, without any node between
Node, other node, sender and receiver each have a processor core of their own; with `wide` each node has three. The boxes are kept for the next time, and only
stopped. First: make release. The Rust program is taken from ~/hero/bin."""
import json, os, shutil, statistics as st, subprocess as sp, sys, time

here = os.path.dirname(os.path.abspath(__file__))
target = os.path.join(here, "..", "target")
NAME, ROUNDS = "test_blood_mycelium_perf", int(sys.argv[1]) if len(sys.argv) > 1 else 3
IMAGE = "localhost/test_communicator_box:1"
# Both threads of a core (of 8): node 1, node 2, sender, receiver.
WIDE = "wide" in sys.argv
CORES = ["1-3,9-11", "4-6,12-14", "7,15", "0,8"] if WIDE else ["1,9", "2,10", "3,11", "4,12"]
KIND = {"b1": "blood", "b2": "blood", "r1": "rust", "r2": "rust", "m1": "blood", "m2": "rust"}
PAIRS = {"blood": ("b1", "b2"), "rust": ("r1", "r2"), "mixed": ("m1", "m2"), "bare": ("b1", "b2")}

def podman(*a, check=True): return sp.run(["podman", *a], check=check, text=True, capture_output=True).stdout.strip()
def box(w): return f"{NAME}_{w}"
def inside(w, *a, check=True): return podman("exec", "--user", "root", "--env", "HOME=/root", box(w), *a, check=check)
def later(w, script): podman("exec", "-d", "--user", "root", "--env", "HOME=/root", box(w), "bash", "-c", script)

def prepare():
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
            peer = f"tcp://{at[other][0]}:9651" if other else ""
            if KIND[w] == "blood":
                s = json.dumps({"on": True, "port": 9651, "peers": [peer] if peer else [], "discovery": False, "interface": "myc", "net": "400::/7", "topics": []})
                later(w, f"mkdir -p /root/hero/var/blood_mycelium; echo '{s}' > /root/hero/var/blood_mycelium/settings.json; echo $$ > /run/node; exec taskset -c {cores} /opt/t/hmycelium --server > /run/log 2>&1")
            else:
                later(w, f"mkdir -p /root/state; echo $$ > /run/node; exec taskset -c {cores} /opt/t/mycelium_server --tun myc --state-dir /root/state {'--peer ' + peer if peer else ''} > /run/log 2>&1")
        later(b, f"exec taskset -c {CORES[3]} /opt/t/flow serve")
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

def measure(p, to):
    a, b = PAIRS[p]
    out = {}
    before = [used(w)[0] for w in (a, b)] if p != "bare" else [0, 0]
    since = time.monotonic()
    out["tcp"] = flow(a, "bulk", to, 2, 1)[0]
    secs = time.monotonic() - since
    if p != "bare":
        gb = out["tcp"] * 2 / 8 / 1000
        for i, w in enumerate((a, b)): out[("cpu_out", "cpu_in")[i]] = (used(w)[0] - before[i]) / gb
    out["tcp8"] = flow(a, "bulk", to, 2, 8)[0]
    n, out["p50"], out["p90"], out["p99"], _ = flow(a, "turns", to, 1)
    load = sp.Popen(["podman", "exec", "--user", "root", box(a), "taskset", "-c", CORES[2], "/opt/t/flow", "bulk", to, "2.5", "1"], stdout=sp.DEVNULL)
    time.sleep(0.5)
    _, out["busy50"], _, out["busy99"], _ = flow(a, "turns", to, 1.2)
    load.wait()
    out["sent"], out["packets"] = flow(a, "small", to, 1, 64)
    if p != "bare": out["mem"] = max(used(w)[1] for w in (a, b))
    return out

ROWS = [("tcp", "TCP, one stream", "Mbit/s"), ("tcp8", "TCP, eight streams", "Mbit/s"), ("packets", "UDP of 64 bytes, received", "packets/s"), ("sent", "the same, sent", "packets/s"), ("p50", "64 bytes there and back, median", "µs"),
        ("p99", "the same, 99%", "µs"), ("busy50", "while TCP runs, median", "µs"), ("busy99", "the same, 99%", "µs"), ("cpu_out", "processor time per GB, sending node", "s"),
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
    got = {p: [] for p in PAIRS}
    for r in range(ROUNDS):
        for p in list(PAIRS) if r % 2 == 0 else reversed(PAIRS): got[p].append(measure(p, to[p]))
finally:
    podman("stop", "-t", "1", *[box(w) for w in KIND], check=False)
json.dump({"rounds": ROUNDS, "load": os.getloadavg(), "at": time.strftime("%Y-%m-%d %H:%M"), "got": got}, open(f"{target}/performance{'_wide' if WIDE else ''}.json", "w"), indent=1)
num = lambda x: f"{x:,.0f}" if x >= 100 else f"{x:.3g}"
print(f"Median of {ROUNDS} rounds, lowest and highest in brackets. Load of the machine: {os.getloadavg()[0]:.0f}\n")
print("| | " + " | ".join(PAIRS) + " |\n|---|" + "---|" * len(PAIRS))
for key, name, unit in ROWS:
    cells = []
    for p in PAIRS:
        v = sorted(x[key] for x in got[p] if key in x)
        cells.append(f"{num(st.median(v))} ({num(v[0])}–{num(v[-1])})" if v else "-")
    print(f"| {name}, {unit} | " + " | ".join(cells) + " |")
