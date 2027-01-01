#!/usr/bin/env python3
"""Both services on this machine, each node with a name, a folder and a network of its own: three supernodes, three edges in one house, two edges alone, and
a router between them that is the internet. Needs sudo. Makes names with test_sn and removes them all.
    supernodes.py [program|fast]    who passes packets on: the program, or the kernel (XDP). Without a word: both, at the same time"""
import json, os, re, shutil, signal, socket, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); TOP = os.path.dirname(HERE); HOW = (sys.argv[1:] or [""])[0]; OUT = TOP + "/target/supernodes/" + HOW
if os.geteuid(): os.execvp("sudo", ["sudo", "-n", sys.executable, os.path.abspath(__file__)] + sys.argv[1:])
SUPERS, HOUSE, ALONE = ["s0", "s1", "s2"], ["e1", "e2", "e3"], ["e4", "e5"]
EDGES = HOUSE + ALONE; NODES = SUPERS + EDGES; MARK = "test_sn_" + HOW[:1] + "_"; NET = MARK + "net"
IP = {n: "10.98.%d.2" % i for i, n in enumerate(SUPERS + ALONE)} | {n: "10.98.100.%d" % (i + 11) for i, n in enumerate(HOUSE)}
running, good, ADDR, KEY = {}, 0, {}, {}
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
    # Only what these nodes made, by their names.
    for n in NODES:
        for d in ("/root/hero/var/" + name(n), "/root/hero/var/sockets/local/" + name(n)): os.path.isdir(d) and shutil.rmtree(d)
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
def name(n): return MARK + n
def env(n): return dict(os.environ, HOME="/root", USER="root", MYCELIUM_TEST_NAME=name(n))
def program(n): return TOP + "/target/hmycelium_" + ("supernode" if n in SUPERS else "edge")
def ask(n, *words, ok=True):
    r = subprocess.run([program(n)] + list(words), env=env(n), capture_output=True, text=True, timeout=20)
    if ok and r.returncode > 1: raise SystemExit("%s %s: %s%s" % (n, words, r.stdout, r.stderr))
    return r.stdout + r.stderr
def state(n, what="status"):
    try: return json.loads(ask(n, what, "--json", ok=False))
    except ValueError: return {}
def start(n):
    running[n] = subprocess.Popen(["ip", "netns", "exec", ns(n), program(n), "--server"], env=env(n), stdout=open("%s/%s.log" % (OUT, n), "a"), stderr=subprocess.STDOUT)
    t = time.time()
    while not state(n).get("key") and time.time() - t < 10: time.sleep(0.05)
def stop(n, how=signal.SIGTERM): running[n].send_signal(how); p = running.pop(n); p.wait(); return p.returncode
def last(n): return json.dumps(state(n))
def home(n): return state(n).get("supernode", -1)
def attached(n): s = state(n); return s.get("attached") and s.get("ready") == 2
def around(n): return state(n).get("neighbours", 0)
def relayed(): return [(t.get("by_program", 0), t.get("by_kernel", 0)) for t in (state(s, "traffic") for s in SUPERS if s in running)]
def give(nodes, supers):
    open(OUT + "/list", "w").write("# NUMBER KEY ENDPOINT AREA\n" + "".join("%d %s %s:9660 test\n" % (SUPERS.index(s), KEY[s], IP[s]) for s in supers))
    for n in nodes: ask(n, "supernodes", OUT + "/list")
def ping(a, b, count=3, every=0.05, more=""):
    o = inside(a, "ping -6 -n -c%d -i%s -W1 %s %s" % (count, every, more, ADDR[b]), True)
    got = int(re.search(r"(\d+) received", o).group(1)) if "received" in o else 0
    t = re.search(r"= [\d.]+/([\d.]+)/", o)
    return got, float(t.group(1)) * 1000 if t else 0
def one(fast):
    print("== packets are passed on by " + ("the kernel" if fast else "the program"), flush=True)
    clean(); build()
    if fast:
        running["net"] = subprocess.Popen(["ip", "netns", "exec", NET, TOP + "/target/hmycelium_supernode", "cable", ",".join("to_" + s for s in SUPERS)], stdout=open(OUT + "/net.log", "w"), stderr=subprocess.STDOUT)
    for n in NODES: start(n); x = state(n); KEY[n], ADDR[n] = x.get("key", ""), x.get("address", "")
    check("each has a key of its own, that only root can read", len(set(KEY.values())) == 8 and all(os.stat("/root/hero/var/%s/secret.key" % name(n)).st_mode & 0o777 == 0o600 for n in NODES))
    check("one that is not on the list does nothing, and says why", not state("s0")["on"] and "not on the list" in state("s0")["trouble"])
    for s in SUPERS:
        if fast: ask(s, "set", "fast", "wan")
    for e in EDGES: ask(e, "set", "interface", "sn0")
    for e in ALONE: ask(e, "set", "discovery", "off")
    give(SUPERS + EDGES, SUPERS[:2])
    until("all edges have a supernode, and a second one ready", lambda: all(attached(e) for e in EDGES), 15)
    if fast: check("the kernel does it", all(f["on"] for s in SUPERS[:2] for f in state(s)["fast"]), str(state("s0")["fast"]))
    check("over UDP, as that works", not any(state(e).get("over_tcp") for e in EDGES))
    until("the three in one house found each other", lambda: all(around(e) == 2 for e in HOUSE) and all(around(e) == 0 for e in ALONE), 10)
    ping("e4", "e5", 3, 0.3)
    # A third supernode comes, while two edges talk.
    p = subprocess.Popen(["ip", "netns", "exec", ns("e4"), "ping", "-6", "-n", "-q", "-i0.01", "-c200", ADDR["e5"]], stdout=subprocess.PIPE, text=True)
    give(SUPERS + EDGES, SUPERS); o = p.communicate()[0]
    check("a new list with a third supernode, and no packet was lost", " 200 received" in o, o.splitlines()[-2] if " 200 received" not in o else "")
    until("all supernodes know all edges", lambda: all(x.get("edges_all") == 5 and x["links"] == 2 and x["all_told"] for x in map(state, SUPERS)), 15)
    check("each says where an edge is", all("supernode %d" % home("e4") in ask(s, "find", ADDR["e4"]) for s in SUPERS))
    for a in EDGES:
        for b in EDGES:
            if a != b: ping(a, b, 2)
    lost = [(a, b) for a in EDGES for b in EDGES if a != b and ping(a, b)[0] != 3]
    check("each edge reaches each other one", not lost, str(lost or ""))
    check("the command ping", "straight" in ask("e1", "ping", ADDR["e2"]) and "over a supernode" in ask("e4", "ping", ADDR["e5"]), ask("e4", "ping", ADDR["e5"]).strip())
    time.sleep(0.6); before = relayed(); ping("e1", "e2", 200, 0.005); time.sleep(0.6); after = relayed()
    check("in one house packets go straight", sum(map(sum, after)) - sum(map(sum, before)) < 20)
    before = relayed(); got, us = ping("e4", "e5", 400, 0.005); time.sleep(0.6); after = relayed()
    by_program, by_kernel = (sum(x[i] for x in after) - sum(x[i] for x in before) for i in (0, 1))
    check("the others over supernodes", got == 400 and (by_kernel if fast else by_program) >= 800, "%d us there and back; passed on by the program %d, by the kernel %d" % (us, by_program, by_kernel))
    if fast: check("the program had nothing to do with them", by_program < 20)
    # What is on the cable: the text, the addresses and the keys of the two that talk.
    secret = [b"heromagic".hex()] + [socket.inet_pton(socket.AF_INET6, ADDR[e]).hex() for e in ALONE] + [KEY[e][k:k + 32] for e in ALONE for k in (0, 64)]
    look = lambda n: subprocess.Popen(["ip", "netns", "exec", n, sys.executable, "-I", "-c", """
import socket, sys, time
s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3)); s.settimeout(0.5); end = time.time() + 2; n = 0; w = [bytes.fromhex(x) for x in sys.argv[1:]]; seen = [0] * len(w)
while time.time() < end:
    try: b = s.recv(4096)
    except OSError: continue
    n += 1; seen = [k + (x in b) for k, x in zip(seen, w)]
print(n, *seen)"""] + secret, stdout=subprocess.PIPE, text=True)
    both = [look(NET), look(ns("e4"))]
    time.sleep(0.4); ping("e4", "e5", 100, 0.01, "-s 100 -p " + b"heromagic".hex()); (n, *seen), (_, *inside_it) = [list(map(int, w.communicate()[0].split())) for w in both]
    check("who listens sees no text, no address and no key", n > 100 and not any(seen) and all(x > 100 for x in inside_it[:3]), "(%d packets looked at; on the machine itself %s times)" % (n, inside_it[:3]))
    # A list of who may come, while it runs.
    ask("e5", "allow", ADDR["e4"]); ask("e5", "set", "allow_all", "off")
    check("who is on the list comes in, and who is not does not", ping("e4", "e5")[0] == 3 and ping("e1", "e5", 5, 0.2)[0] == 0 and "may not talk" in ask("e5", "ping", ADDR["e1"]))
    ask("e5", "refuse", ADDR["e4"]); check("taken off it, that one is out at once", ping("e4", "e5", 5, 0.2)[0] == 0); ask("e5", "set", "allow_all", "on")
    check("and in again", ping("e4", "e5", 5, 0.2)[0] >= 3)
    # A supernode dies without a word while two edges talk.
    dead = SUPERS[home("e4")]
    p = subprocess.Popen(["ip", "netns", "exec", ns("e4"), "ping", "-6", "-n", "-D", "-i0.02", "-c400", ADDR["e5"]], stdout=subprocess.PIPE, text=True)
    time.sleep(1); stop(dead, signal.SIGKILL); o = p.communicate()[0]
    t = [float(x) for x in re.findall(r"^\[([\d.]+)\] \d+ bytes", o, re.M)]; gap = max(b - a for a, b in zip(t, t[1:]))
    check("supernode %s was killed, and e4 went on" % dead, 0 < gap <= 3.5 and time.time() - t[-1] < 1.5, "after %.1f s" % gap)
    start(dead)
    until("it came back by itself with its list, and learned all again", lambda: state(dead).get("edges_all") == 5, 25)
    # No internet, and one of the house starts again with nobody to ask.
    for s in SUPERS: inside("net", "ip link set to_%s down" % s)
    time.sleep(1); check("without internet the house goes on", ping("e1", "e2", 20)[0] >= 18); stop("e3", signal.SIGKILL); start("e3")
    check("it has the same address after a new start", state("e3").get("address") == ADDR["e3"])
    until("one that starts then finds the others", lambda: around("e3") == 2, 8)
    ping("e1", "e3", 3, 0.3); check("and talks with them", ping("e3", "e1")[0] == 3 and ping("e2", "e3", 5, 0.3)[0] >= 3)
    for s in SUPERS: inside("net", "ip link set to_%s up" % s)
    until("with internet all find a supernode again", lambda: all(attached(e) for e in EDGES), 40)
    ping("e1", "e5", 3, 0.3); check("and each other", ping("e1", "e5")[0] == 3 and ping("e5", "e3", 5, 0.3)[0] >= 3)
    speed()
    tcp()
    check("a wrong setting is refused, and changes nothing", "is not an address" in ask("e1", "allow", "::1") and "at most 15" in ask("e1", "set", "interface", "a/b") and state("e1")["interface"] == "sn0")
    check("all stop when asked, and leave no socket", all([stop(n) == 0 for n in list(running)]) and not any(os.path.exists("/root/hero/var/sockets/local/%s/rpc_bin.sock" % name(n)) for n in NODES))
def tcp():
    """A network that lets no UDP out, as in some hotels and offices."""
    wall = lambda how: inside("net", "iptables -%s FORWARD -p udp -s %s -j DROP" % (how, IP["e4"]))
    over = lambda e: state(e).get("over_tcp") and attached(e)
    until("all go over UDP", lambda: all(attached(e) and not state(e).get("over_tcp") for e in EDGES), 30)
    wall("I"); until("e4 may send no UDP any more, and goes over TCP", lambda: over("e4"), 20)
    until("the supernodes see it", lambda: sum(state(x).get("tcp_here", 0) for x in SUPERS) >= 2, 5)
    ping("e4", "e5", 5, 0.3); n, us = ping("e4", "e5", 200, 0.01); m, _ = ping("e1", "e4", 20, 0.02)
    check("it talks with the others, and they with it", n >= 199 and m >= 19, "%d of 200, %d us there and back" % (n, us))
    for size in (1300, 20000): check("pings of %d bytes" % size, ping("e4", "e5", 20, 0.02, "-s %d" % size)[0] >= 19)
    speed([("e4", "e5", "one of them over TCP")])
    dead = SUPERS[home("e4")]; stop(dead, signal.SIGKILL)
    until("its supernode was killed, and another has it, over TCP too", lambda: state("e4").get("over_tcp") and state("e4").get("attached") and SUPERS[home("e4")] != dead, 20); start(dead); until("and a second one ready", lambda: over("e4") and attached("e5"), 20)
    ask("e5", "set", "tcp", "always"); until("one that was told to goes over TCP", lambda: over("e5"), 20); check("both over TCP", ping("e4", "e5", 20, 0.05)[0] >= 19)
    ask("e5", "set", "tcp", "never"); until("and over UDP again", lambda: not state("e5").get("over_tcp") and attached("e5"), 20)
    wall("D"); until("UDP works again, and e4 finds that out", lambda: not state("e4").get("over_tcp") and attached("e4"), 90)
    until("and nobody is there over TCP", lambda: sum(state(x).get("tcp_here", 0) for x in SUPERS) == 0, 5); check("and it still talks", ping("e4", "e5", 10, 0.1)[0] >= 9)
def speed(pairs=(("e4", "e5" , "over supernodes"), ("e1", "e2", "straight"))):
    for a, b, what in pairs:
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
