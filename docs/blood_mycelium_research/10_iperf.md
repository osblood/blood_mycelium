# iperf3 over the interface

**Two edges, each in a container, with `iperf3` over their tun interface: TCP and UDP, straight and over one to four supernodes.** Written by `make test-iperf` on 1 January 2027.

Four supernodes and two edges, six containers on one Docker network. All share one machine and its processors, and the network between them has no limit. So these numbers say what the processor can do, not what an internet line gives. Only the edges have a tun interface.

For three and four supernodes some of them cannot reach each other, and the way over the others is found by itself.

## Passed on by the app

| Mbit/s that arrived | Without it | Straight | One | Two | Three | Four |
|---|---|---|---|---|---|---|
| TCP, one connection | 45,538 | 19,148 | 7,063 | 9,054 | 5,001 | 9,446 |
| TCP, eight connections | 313,852 | 17,102 | 6,951 | 7,953 | 5,077 | 7,305 |
| TCP, both ways at once | 98,980 | 19,197 | 6,657 | 6,692 | 6,222 | 5,955 |
| UDP, 200 Mbit/s | 200 | 200 | 200 | 200 | 200 | 200 |
| UDP, small packets, 50 Mbit/s | 50 | 50 | 50 | 50 | 50 | 50 |
| UDP, as fast as it goes | 2,924 (0.076% lost) | 7,060 (0.676% lost) | 6,957 (1.05% lost) | 6,769 (2.303% lost) | 6,304 (5.594% lost) | 4,274 (28.641% lost) |

## Passed on by the kernel (XDP)

| Mbit/s that arrived | Without it | Straight | One | Two | Three | Four |
|---|---|---|---|---|---|---|
| TCP, one connection | 45,538 | 19,148 | 4,255 | 5,039 | 5,151 | 2,477 |
| TCP, eight connections | 313,852 | 17,102 | 5,544 | 5,859 | 5,892 | 4,205 |
| TCP, both ways at once | 98,980 | 19,197 | 4,390 | 5,360 | 5,044 | 3,269 |
| UDP, 200 Mbit/s | 200 | 200 | 200 | 200 | 200 | 198 (0.783% lost) |
| UDP, small packets, 50 Mbit/s | 50 | 50 | 50 | 50 | 50 | 50 (0.645% lost) |
| UDP, as fast as it goes | 2,924 (0.076% lost) | 7,060 (0.676% lost) | 5,339 (14.858% lost) | 5,786 (9.55% lost) | 5,638 (9.282% lost) | 5,158 (10.719% lost) |

```chart
type   = "bar"
title  = "TCP, one connection, Mbit/s (higher is better)"
height = 300
x      = ["one supernode", "two supernodes", "three supernodes", "four supernodes"]

[[series]]
name = "passed on by the app"
data = [7062.9, 9053.9, 5001.0, 9446.0]

[[series]]
name = "passed on by the kernel"
data = [4254.8, 5039.2, 5151.3, 2477.0]
```

```chart
type   = "bar"
title  = "TCP, eight connections, Mbit/s (higher is better)"
height = 300
x      = ["one supernode", "two supernodes", "three supernodes", "four supernodes"]

[[series]]
name = "passed on by the app"
data = [6950.8, 7953.3, 5076.7, 7305.1]

[[series]]
name = "passed on by the kernel"
data = [5543.8, 5858.7, 5891.9, 4204.6]
```

| Ping there and back | One | Two | Three | Four |
|---|---|---|---|---|
| By the app | 0.08 ms | 0.11 ms | 0.14 ms | 0.16 ms |
| By the kernel | 0.08 ms | 0.10 ms | 0.11 ms | 1.12 ms |

- **Without it** is the Docker network alone, with large packets that Linux never cuts. **Straight** is two edges that found each other on the same network.
- **As fast as it goes** sends more than can be handled, so much is lost: that is the test. What counts is what arrived.
- **The kernel's work has threads of its own here.** On virtual cables Linux else does it with the processor of who sends, and then the sender is slower. A real supernode is another machine.
- **Here the app is often faster than the kernel, and that says little about real machines.** Between containers Linux hands over up to 64 packets as one piece, and the app passes them on so. XDP sees each packet alone, as it is on a real cable, and the edge that gets them too.
- **The edge is the limit**, also without a supernode between them: two threads seal and open packets, and one does all else. Packets go through Linux in pieces of up to 64, on the interface and on the network; each is still sealed by itself.
- **Lost** counts what `iperf3` did not get, also what came out of the interface and what it was too late to take. At 200 Mbit/s that was 287 of 326 lost packets in this run; with small packets our network lost at most 0.6% itself.
- Each test takes 2 seconds. Other work runs on this machine, and from run to run a number can differ by a third or more.
