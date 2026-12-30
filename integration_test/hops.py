"""The nodes on the way to an IPv6 address, as traceroute finds them: hops.py ADDRESS"""
import socket, sys
to, way = sys.argv[1], []
for hops in range(1, 9):
    out = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
    icmp = socket.socket(socket.AF_INET6, socket.SOCK_RAW, socket.IPPROTO_ICMPV6)
    icmp.settimeout(3)
    out.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_UNICAST_HOPS, hops)
    out.sendto(b"x" * 32, (to, 33434 + hops))
    try:
        while True:
            data, who = icmp.recvfrom(2000)
            if data[0] in (1, 3): break
    except TimeoutError:
        way.append("*"); continue
    way.append(who[0])
    if who[0] == to: break
print(*way)
