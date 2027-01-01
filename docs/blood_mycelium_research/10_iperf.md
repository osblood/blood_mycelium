# iperf3 over the interface

**Two edges, each in a container, with `iperf3` over their tun interface: TCP and UDP, straight and over one to four supernodes.** Written by `make test-iperf` on 1 January 2027.

Four supernodes and two edges, six containers on one Docker network. All share one machine and its processors, and the network between them has no limit. So these numbers say what the processor can do, not what an internet line gives. Only the edges have a tun interface.

For three and four supernodes some of them cannot reach each other, and the way over the others is found by itself.

## Passed on by the app

| Mbit/s that arrived | Without it | Straight | One | Two | Three | Four |
|---|---|---|---|---|---|---|
| TCP, one connection | 50,234 | 1,754 | 1,122 | 1,620 | 1,325 | 1,202 |
| TCP, eight connections | 334,186 | 1,632 | 1,021 | 1,596 | 1,010 | 1,441 |
| TCP, both ways at once | 92,820 | 1,990 | 1,218 | 1,619 | 1,208 | 1,462 |
| UDP, 200 Mbit/s | 200 | 200 | 200 | 198 (0.699% lost) | 200 (0.175% lost) | 200 |
| UDP, small packets, 50 Mbit/s | 50 | 50 | 50 | 50 | 50 | 50 (0.4% lost) |
| UDP, as fast as it goes | 2,912 (0.049% lost) | 1,928 (70.992% lost) | 1,562 (72.33% lost) | 2,024 (71.363% lost) | 1,712 (73.65% lost) | 1,582 (74.953% lost) |

## Passed on by the kernel (XDP)

| Mbit/s that arrived | Without it | Straight | One | Two | Three | Four |
|---|---|---|---|---|---|---|
| TCP, one connection | 50,234 | 1,754 | 2,167 | 1,830 | 1,831 | 1,536 |
| TCP, eight connections | 334,186 | 1,632 | 2,156 | 1,564 | 1,921 | 1,874 |
| TCP, both ways at once | 92,820 | 1,990 | 2,168 | 1,365 | 2,210 | 2,180 |
| UDP, 200 Mbit/s | 200 | 200 | 200 | 199 (0.235% lost) | 199 (0.231% lost) | 200 |
| UDP, small packets, 50 Mbit/s | 50 | 50 | 50 (0.112% lost) | 50 (0.864% lost) | 50 (0.093% lost) | 50 (0.109% lost) |
| UDP, as fast as it goes | 2,912 (0.049% lost) | 1,928 (70.992% lost) | 2,332 (64.194% lost) | 1,322 (75.245% lost) | 2,349 (63.342% lost) | 2,225 (64.39% lost) |

```chart
type   = "bar"
title  = "TCP, one connection, Mbit/s (higher is better)"
height = 300
x      = ["one supernode", "two supernodes", "three supernodes", "four supernodes"]

[[series]]
name = "passed on by the app"
data = [1121.5, 1619.6, 1325.1, 1202.1]

[[series]]
name = "passed on by the kernel"
data = [2166.7, 1830.1, 1831.2, 1536.0]
```

```chart
type   = "bar"
title  = "TCP, eight connections, Mbit/s (higher is better)"
height = 300
x      = ["one supernode", "two supernodes", "three supernodes", "four supernodes"]

[[series]]
name = "passed on by the app"
data = [1021.4, 1596.5, 1009.9, 1441.0]

[[series]]
name = "passed on by the kernel"
data = [2155.8, 1563.6, 1921.4, 1874.2]
```

| Ping there and back | One | Two | Three | Four |
|---|---|---|---|---|
| By the app | 0.20 ms | 0.14 ms | 0.11 ms | 0.29 ms |
| By the kernel | 0.08 ms | 0.19 ms | 0.37 ms | 0.12 ms |

- **Without it** is the Docker network alone, with large packets that Linux never cuts. **Straight** is two edges that found each other on the same network.
- **As fast as it goes** sends more than can be handled, so much is lost: that is the test. What counts is what arrived.
- **The kernel's work has threads of its own here.** On virtual cables Linux else does it with the processor of who sends, and then the sender is slower: some 1.1 Gbit/s over two supernodes. A real supernode is another machine.
- **The edge is the limit**, also without a supernode between them: it seals each packet, and has one thread.
- **Lost** counts what `iperf3` did not get, also what came out of the interface and what it was too late to take. At 200 Mbit/s that was 558 of 558 lost packets in this run; with small packets our network lost at most 0.8% itself.
- Each test takes 2 seconds. Other work runs on this machine, and from run to run a number can differ by a third or more.
