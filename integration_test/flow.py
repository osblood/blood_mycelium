"""How fast TCP goes: flow.py take SECONDS, and flow.py give SECONDS ADDRESS"""
import socket, sys, time
what, secs = sys.argv[1], float(sys.argv[2])
if what == "take":
    ear = socket.create_server(("::", 5201), family=socket.AF_INET6)
    ear.settimeout(10)
    c, _ = ear.accept()
    room, n, since = bytearray(1 << 20), 0, time.monotonic()
    while k := c.recv_into(room): n += k
    print(f"{n * 8 / (time.monotonic() - since) / 1e6:.0f} Mbit/s")
else:
    for _ in range(50):
        try: c = socket.create_connection((sys.argv[3], 5201), 2); break
        except OSError: time.sleep(0.1)
    block, end = bytes(1 << 18), time.monotonic() + secs
    while time.monotonic() < end: c.sendall(block)
    c.close()
