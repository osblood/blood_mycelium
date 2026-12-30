"""A bad line for UDP between two nodes: what comes at port LISTEN goes to port TO of this machine, and back. Of the packets some
are lost, come twice, come late, or are damaged, and now and then strangers send something that is no packet at all.

bad_line.py LISTEN TO SECONDS"""
import random, select, socket, sys, time

listen, to, secs = int(sys.argv[1]), int(sys.argv[2]), float(sys.argv[3])
r = random.Random(7)
front = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
front.bind(("127.0.0.1", listen))
backs, late, end = {}, [], time.time() + secs
stranger = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
n = dict(passed=0, lost=0, twice=0, late=0, damaged=0, junk=0)


def damaged(b):
    b = bytearray(b)
    how = r.randrange(4)
    if how == 0: return bytes(b[: r.randrange(1, len(b) + 1)])
    if how == 1: return bytes(b) + r.randbytes(r.randrange(1, 60))
    for _ in range(r.randrange(1, 9)): b[r.randrange(min(len(b), 40) if how == 2 else len(b))] = r.randrange(256)
    return bytes(b)


def junk():
    size = r.choice((1, 20, 21, 40, 43, 100, 1200, 1452))
    b = bytearray(r.randbytes(size))
    how = r.randrange(5)
    if how == 1: b[0] = 0x40 | b[0] & 0x3F  # a short header, of a connection that nobody knows
    if how == 2: b[:5] = bytes([0xC0 | b[0] & 0x3F]) + r.choice((b"\0\0\0\1", b"\0\0\0\0", b"\x1a\x2a\x3a\x4a"))[: size - 1]
    if how >= 3 and size > 30: b[:6] = bytes([0xC0 | b[0] & 0x0F, 0, 0, 0, 1, r.choice((8, 20, 21, 255))])
    return bytes(b)


def send(s, b, where):
    x = r.random()
    if x < 0.01: n["lost"] += 1; return
    if x < 0.02: late.append((time.time() + r.random() / 20, s, b, where)); n["late"] += 1; return
    if x < 0.03: s.sendto(damaged(b), where); n["damaged"] += 1  # and the good one too, or nothing is learned from it
    if x < 0.04: s.sendto(b, where); n["twice"] += 1
    s.sendto(b, where)
    n["passed"] += 1


while time.time() < end:
    ready, _, _ = select.select([front, *backs.values()], [], [], 0.005)
    for s in ready:
        for _ in range(64):
            try: b, who = s.recvfrom(65535, socket.MSG_DONTWAIT)
            except (BlockingIOError, ConnectionError): break
            if s is front:
                if who not in backs: backs[who] = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); backs[who].setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)
                send(backs[who], b, ("127.0.0.1", to))
            else: send(front, b, next(k for k, v in backs.items() if v is s))
    for x in [x for x in late if x[0] < time.time()]: late.remove(x); x[1].sendto(x[2], x[3])
    for _ in range(3): stranger.sendto(junk(), ("127.0.0.1", to)); n["junk"] += 1
print(" ".join(f"{k} {v}" for k, v in n.items()))
