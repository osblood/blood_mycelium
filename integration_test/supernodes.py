#!/usr/bin/env python3
"""The real programs on this machine, each in a network of its own: three supernodes, three edges in one house, two edges alone, and
a router between them that is the internet. Needs sudo. Makes names with test_sn and removes them all.
    supernodes.py [program|fast]    who passes packets on: the program, or the kernel (XDP). Without a word: both, at the same time"""
import json, os, re, signal, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); TOP = os.path.dirname(HERE); HOW = (sys.argv[1:] or [""])[0]; OUT = TOP + "/target/supernodes/" + HOW
if os.geteuid(): os.execvp("sudo", ["sudo", "-n", sys.executable, os.path.abspath(__file__)] + sys.argv[1:])
SUPERS, HOUSE, ALONE = ["s0", "s1", "s2"], ["e1", "e2", "e3"], ["e4", "e5"]
EDGES = HOUSE + ALONE; NODES = SUPERS + EDGES; MARK = "test_sn_" + HOW[:1] + "_"; NET = MARK + "net"
IP = {n: "10.98.%d.2" % i for i, n in enumerate(SUPERS + ALONE)} | {n: "10.98.100.%d" % (i + 11) for i, n in enumerate(HOUSE)}
running, good = {}, 0
def sh(c, ok=False):
    r = subprocess.run(c, shell=True, capture_output=True, text=True)
    if r.returncode and not ok: raise SystemExit("%s\n%s%s" % (c, r.stdout, r.stderr))
    return r.stdout
def ns(n): return MARK + n
def inside(n, c, ok=False): return sh("ip netns exec %s %s" % (ns(n), c), ok)
def check(what, yes, more=""):
    global good
    if not yes: raise SystemExit("WRONG: %s %s" % (what, more))
    good += 1; print("  good: %s %s" % (what, more), flush=True)
def until(what, f, secs):
    t = time.time()
    while time.time() - t < secs:
        if f(): return check(what, True, "(%.1f s)" % (time.time() - t))
        time.sleep(0.1)
    check(what, False, "within %d s\n%s" % (secs, "\n".join("%s: %s" % (n, last(n)) for n in running)))
def clean():
    for p in running.values(): p.kill(); p.wait()
    running.clear()
    for n in NODES + ["net"]: sh("ip netns del " + ns(n), True)
def build():
    os.makedirs(OUT, exist_ok=True)
    for n in NODES + ["net"]: sh("ip netns add " + ns(n)); inside(n, "ip link set lo up")
    inside("net", "sysctl -qw net.ipv4.ip_forward=1"); inside("net", "ip link add house type bridge"); inside("net", "ip addr add 10.98.100.1/24 dev house"); inside("net", "ip link set house up")
    for n in NODES:
        sh("ip link add wan netns %s type veth peer name to_%s netns %s" % (ns(n), n, NET))
        inside(n, "ethtool -K wan tx off gro on", True); inside("net", "ethtool -K to_%s tx off gro on" % n, True)
        gate = IP[n].rsplit(".", 1)[0] + ".1"
        if n in HOUSE: inside("net", "ip link set to_%s master house" % n)
        else: inside("net", "ip addr add %s/24 dev to_%s" % (gate, n))
        inside(n, "ip addr add %s/24 dev wan" % IP[n]); inside(n, "ip link set wan up"); inside("net", "ip link set to_%s up" % n); inside(n, "ip route add default via " + gate)
    global ADDR
    ADDR, lines = {}, []
    for n in NODES:
        kind = "supernode" if n in SUPERS else "edge"
        key, ADDR[n] = sh("%s/target/hmycelium_%s key --secret %s/%s.secret" % (TOP, kind, OUT, n)).split()
        if n in SUPERS: lines.append("%d %s %s:9660 test" % (SUPERS.index(n), key, IP[n]))
    open(OUT + "/list", "w").write("\n".join(lines) + "\n")
def start(n, fast=False, more=""):
    c = "%s/target/hmycelium_%s run --secret %s/%s.secret --list %s/list --say 1 %s" % (TOP, "supernode" if n in SUPERS else "edge", OUT, n, OUT, more)
    if n in SUPERS and fast: c += " --fast wan"
    running[n] = subprocess.Popen(["ip", "netns", "exec", ns(n)] + c.split(), stdout=open("%s/%s.log" % (OUT, n), "w"), stderr=subprocess.STDOUT)
def stop(n, how=signal.SIGTERM): running[n].send_signal(how); running.pop(n).wait()
def last(n):
    l = [x for x in open("%s/%s.log" % (OUT, n)).read().splitlines() if x.startswith(("supernode ", "edges ")) and ("attached" in x or "told" in x)]
    return l[-1] if l else ""
def number(n, word): m = re.search(r"\b%s (\d+)" % word, last(n)); return int(m.group(1)) if m else 0
def home(n): m = re.match(r"supernode (\d+)", last(n)); return int(m.group(1)) if m else -1
def ping(a, b, count=3, every=0.05, more=""):
    o = inside(a, "ping -6 -n -c%d -i%s -W1 %s %s" % (count, every, more, ADDR[b]), True)
    got = int(re.search(r"(\d+) received", o).group(1)) if "received" in o else 0
    t = re.search(r"= [\d.]+/([\d.]+)/", o)
    return got, float(t.group(1)) * 1000 if t else 0
def relayed(): return [(number(s, "program"), number(s, "kernel")) for s in SUPERS if s in running]
def one(fast):
    print("== packets are passed on by " + ("the kernel" if fast else "the program"), flush=True)
    clean(); build()
    if fast: running["net"] = subprocess.Popen(["ip", "netns", "exec", NET, TOP + "/target/hmycelium_supernode", "cable", "--at", ",".join("to_" + s for s in SUPERS)], stdout=open(OUT + "/net.log", "w"), stderr=subprocess.STDOUT)
    for s in SUPERS: start(s, fast)
    time.sleep(0.5)
    for e in EDGES: start(e)
    until("all edges have a supernode, and a second one ready", lambda: all("attached true ready 2" in last(e) for e in EDGES), 15)
    until("all supernodes know all edges", lambda: all(last(s).startswith("edges 5 ") and "told true" in last(s) for s in SUPERS), 10)
    until("the three in one house found each other, and nobody else", lambda: all(number(e, "around") == 2 for e in HOUSE) and all(number(e, "around") == 0 for e in ALONE), 10)
    for a in EDGES:
        for b in EDGES:
            if a != b: ping(a, b, 2)
    lost = [(a, b) for a in EDGES for b in EDGES if a != b and ping(a, b)[0] != 3]
    check("each edge reaches each other one", not lost, str(lost or ""))
    time.sleep(1.2); before = relayed(); ping("e1", "e2", 200, 0.005); time.sleep(1.2); after = relayed()
    check("in one house packets go straight", sum(map(sum, after)) - sum(map(sum, before)) < 20)
    before = relayed(); got, us = ping("e4", "e5", 400, 0.005); time.sleep(1.2); after = relayed()
    by_program, by_kernel = (sum(x[i] for x in after) - sum(x[i] for x in before) for i in (0, 1))
    check("the others over supernodes", got == 400 and (by_kernel if fast else by_program) >= 800, "%d us there and back; passed on by the program %d, by the kernel %d" % (us, by_program, by_kernel))
    if fast: check("the program had nothing to do with them", by_program < 20)
    # What is on the cable.
    look = lambda n: subprocess.Popen(["ip", "netns", "exec", n, sys.executable, "-I", "-c", """
import socket, time
s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3)); s.settimeout(0.5); end = time.time() + 2; n = seen = 0
while time.time() < end:
    try: b = s.recv(4096)
    except OSError: continue
    n += 1; seen += b'heromagic' in b
print(n, seen)"""], stdout=subprocess.PIPE, text=True)
    both = [look(NET), look(ns("e4"))]
    time.sleep(0.4); ping("e4", "e5", 100, 0.01, "-s 100 -p " + b"heromagic".hex()); (n, seen), (_, inside_it) = [map(int, w.communicate()[0].split()) for w in both]
    check("nothing of it can be read on the way", n > 100 and seen == 0 and inside_it > 100, "(%d packets looked at; on the machine itself it is seen %d times)" % (n, inside_it))
    # A supernode dies without a word while two edges talk.
    dead = SUPERS[home("e4")]
    p = subprocess.Popen(["ip", "netns", "exec", ns("e4"), "ping", "-6", "-n", "-D", "-i0.02", "-c400", ADDR["e5"]], stdout=subprocess.PIPE, text=True)
    time.sleep(1); stop(dead, signal.SIGKILL); o = p.communicate()[0]
    t = [float(x) for x in re.findall(r"^\[([\d.]+)\] \d+ bytes", o, re.M)]; gap = max(b - a for a, b in zip(t, t[1:]))
    check("supernode %s was killed, and e4 went on" % dead, 0 < gap <= 3.5 and time.time() - t[-1] < 1.5, "after %.1f s" % gap)
    start(dead, fast)
    until("it came back and learned all again", lambda: last(dead).startswith("edges 5 "), 25)
    # No internet, and one of the house starts again with nobody to ask.
    for s in SUPERS: inside("net", "ip link set to_%s down" % s)
    time.sleep(1); check("without internet the house goes on", ping("e1", "e2", 20)[0] >= 18); stop("e3", signal.SIGKILL); start("e3")
    until("one that starts then finds the others", lambda: number("e3", "around") == 2, 8)
    ping("e1", "e3", 3, 0.3); check("and talks with them", ping("e3", "e1")[0] == 3 and ping("e2", "e3", 5, 0.3)[0] >= 3)
    for s in SUPERS: inside("net", "ip link set to_%s up" % s)
    until("with internet all find a supernode again", lambda: all("attached true ready 2" in last(e) for e in EDGES), 40)
    ping("e1", "e5", 3, 0.3); check("and each other", ping("e1", "e5")[0] == 3 and ping("e5", "e3", 5, 0.3)[0] >= 3)
    # A list of who may come.
    stop("e5"); open(OUT + "/only", "w").write(ADDR["e4"] + "\n"); start("e5", more="--only %s/only" % OUT)
    until("e5 is back, with a list", lambda: "attached true" in last("e5"), 10)
    ping("e4", "e5", 3, 0.3); check("who is on it comes in, and who is not does not", ping("e4", "e5")[0] == 3 and ping("e1", "e5", 5, 0.2)[0] == 0)
    speed(fast)
    for n in list(running): stop(n)
    check("all stop when asked", all("stopped" in open("%s/%s.log" % (OUT, n)).read() for n in NODES))
def speed(fast):
    for a, b, what in (("e4", "e5" , "over supernodes"), ("e1", "e2", "straight")):
        if b == "e5": stop("e5"); start("e5"); until("e5 without a list", lambda: "attached true" in last("e5"), 10); ping(a, b, 3, 0.3)
        s = subprocess.Popen(["ip", "netns", "exec", ns(b), sys.executable, "-I", "-c", """
import socket, time
l = socket.socket(socket.AF_INET6); l.setsockopt(1, 2, 1); l.bind(('::', 5201)); l.listen(); c = l.accept()[0]; n = 0; t = time.time()
while (k := len(c.recv(1 << 20))): n += k
print(round(n * 8 / (time.time() - t) / 1e6))"""], stdout=subprocess.PIPE, text=True); time.sleep(0.5)
        subprocess.run(["ip", "netns", "exec", ns(a), sys.executable, "-I", "-c", """
import socket, sys, time
c = socket.create_connection((sys.argv[1], 5201), 5); b = bytes(1 << 18); end = time.time() + 3
while time.time() < end: c.sendall(b)""", ADDR[b]], timeout=20)
        print("  speed %s: %s Mbit/s over one connection" % (what, s.communicate(timeout=20)[0].strip()), flush=True)
if not HOW:
    both = [subprocess.Popen([sys.executable, os.path.abspath(__file__), h], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for h in ("program", "fast")]
    said = [p.communicate()[0] for p in both]; print("".join(said)); sys.exit(any(p.returncode for p in both))
try: one(HOW == "fast"); print("all %d good" % good)
finally: clean()
