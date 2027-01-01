#!/usr/bin/env python3
"""How 4,000 supernodes come to know where 1,000,000 edges are: a model, not a measurement.
Supernodes stand in 20 cities. A message takes the distance at 2/3 of the speed of light, 1.5 times as far as the crow flies, and 1 ms.
One in a hundred is lost, and sent again after the time there and back and 20 ms. What has changed is collected for 100 ms before it goes."""
import math, random, sys
random.seed(7)
S, E, BATCH, LOST = 4000, 1_000_000, 100.0, 0.01
CITIES = [(50.1, 8.7), (51.5, -.1), (40.7, -74), (37.4, -122), (1.35, 103.8), (35.7, 139.7), (-33.9, 151.2), (-23.5, -46.6), (19, 72.8), (25.2, 55.3),
          (-26.2, 28), (30, 31.2), (47.6, -122.3), (41.9, -87.6), (48.9, 2.35), (59.3, 18.1), (22.3, 114.2), (37.6, 127), (-1.3, 36.8), (52.2, 21)]
def km(a, b):
    (x, y), (u, v) = [(math.radians(p), math.radians(q)) for p, q in (a, b)]
    return 12742 * math.asin(math.sqrt(math.sin((u - x) / 2) ** 2 + math.cos(x) * math.cos(u) * math.sin((v - y) / 2) ** 2))
N = len(CITIES); ONE = [[km(a, b) * 1.5 / 200 + 1 for b in CITIES] for a in CITIES]
def trip(a, b):
    t = ONE[a][b] * random.uniform(1, 1.15)
    while random.random() < LOST: t += 2 * ONE[a][b] + 20
    return t
at = [random.randrange(N) for _ in range(S)]; who = [[i for i in range(S) if at[i] == c] for c in range(N)]
def pct(v, p): v = sorted(v); return v[min(len(v) - 1, int(len(v) * p))]
def direct(o): w = random.uniform(0, BATCH); return [w + trip(at[o], at[i]) for i in range(S) if i != o]
def regions(o):
    """To one in each city, and that one to all in its city."""
    w, out = random.uniform(0, BATCH), []
    for c in range(N): h = w + trip(at[o], c); out += [h + trip(c, c) for _ in who[c]]
    return out
def gossip(o, fan=6, every=100.0):
    """Each that hears it tells 6 others, chosen at random, at its next turn, for four turns."""
    import heapq
    t, q = {o: 0.0}, [(0.0, o, 0)]
    while q:
        now, i, turn = heapq.heappop(q)
        go = now + (random.uniform(0, every) if turn == 0 else every)
        for j in random.sample(range(S), fan):
            if random.random() < LOST: continue
            h = go + ONE[at[i]][at[j]]
            if j not in t or h < t[j]:
                new = j not in t; t[j] = h
                if new: heapq.heappush(q, (h, j, 0))
        if turn < 3: heapq.heappush(q, (go, i, turn + 1))
    del t[o]; return list(t.values())
print(f"A change of one edge, until the others know (ms), {S} supernodes\n{'':34}{'half':>7}{'99%':>7}{'the last':>10}{'reached':>9}")
for name, f, n in (("straight to each", direct, 60), ("over one in each city", regions, 60), ("gossip, 6 others, 4 times", gossip, 6)):
    runs = [f(random.randrange(S)) for _ in range(n)]; every = [x for r in runs for x in r]
    print(f"{name:34}{pct(every, .5):7.0f}{pct(every, .99):7.0f}{pct([max(r) for r in runs], .5):10.0f}{len(every) / n / (S - 1) * 100:8.1f}%")
asks = []
for _ in range(50000):
    a = random.randrange(N); o = sorted((ONE[a][random.randrange(N)] for _ in range(3)))[0]; asks.append(2 * o)
print(f"\nAsking one of three keepers instead, before the first packet (ms): half {pct(asks, .5):.0f}, 99% {pct(asks, .99):.0f}, then from memory")
ROW, HEAD = 14, 90   # edge 8, counter 4, supernode 2; and IPv6, UDP, seal
PROVEN = ROW + 32 + 64 + 8  # with the key and the signature of the edge, and a time
print(f"\nWhat it costs each supernode when all keep all ({ROW} bytes a row, {PROVEN} with the signature of the edge)\n{'moves of an edge in a day':>26}{'changes/s':>11}{'packets/s in':>14}{'kbit/s in':>11}{'signed':>8}{'kbit/s out, straight':>22}")
for m in (1, 10, 100, 1000):
    u = E * m / 86400; batches = S * (1 - math.exp(-u / S * BATCH / 1000)) / (BATCH / 1000)
    plain, proven = (batches * HEAD + u * ROW) * 8 / 1000, (batches * HEAD + u * PROVEN) * 8 / 1000
    print(f"{m:26}{u:11.0f}{batches:14.0f}{plain:11.0f}{proven:8.0f}{proven:22.0f}")
print("\nAll at once (rows with a signature)")
for name, n in (("one supernode stops", E // S), ("a city with 200 of them stops", 200 * E // S), ("everything starts again", E)):
    print(f"{name:32}{n:9,} edges move: {n * PROVEN / 1e6:8.2f} MB to each supernode, {n * PROVEN * 8 / 1e8:6.2f} s at 100 Mbit/s")
print(f"\nTo see that one is gone within 3 s, each says hello to each other each second: {S - 1} packets/s, {(S - 1) * 110 * 8 / 1e6:.1f} Mbit/s, each way\nAll rows for one that starts: {E * ROW / 1e6:.0f} MB, {E * PROVEN / 1e6:.0f} MB with signatures")
