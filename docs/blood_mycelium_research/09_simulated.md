# Simulated: 20 supernodes and 100 edges

**The real services, 14 things that happen to them, and 9,900 ways between edges: all of them work, and nothing stays broken.** Written by `make simulate` on 1 January 2027.

Everything runs in one container, without root on the machine: 120 nodes, each in a network of its own, on a small internet with five regions. Flows of hero_reflex start it and go through the steps, over hero_system_sal.

```bash
make simulate        # seven minutes. It writes this page again
make simulate-fast   # the same as root, with the relay in the kernel
```

## The small internet

| | One way | Mbit/s | Lost |
|---|---|---|---|
| Between regions: Europe, America, Asia, Brazil, Australia | 45 to 150 ms | no limit | 0.01% |
| To a supernode, 4 in each region | 0.3 ms | 1,000 | |
| To an edge in the open, 4 in each region | 1 ms | 500 | |
| To a home, 7 in each region, behind NAT | 5 ms | 250 in, 50 out | 0.02% |

In three homes of each region there are four edges, in the others one. All homes have the same addresses inside, as real ones. Measured without our network on it, a way took at most 0.2 ms more or less than it should.

## When all goes well

Each edge sends to each of the 99 others at the same time.

| | Ways | Half of the packets within | 99% within | Lost |
|---|---|---|---|---|
| in one home | 180 | 0.0 ms | 0.4 ms | 0.000% |
| in one region | 1,720 | 10.7 ms | 11.4 ms | 0.037% |
| far apart | 8,000 | 93.4 ms | 161.3 ms | 0.036% |

- **The way over supernodes takes 1.3 ms more than the shortest way there is**, and at most 1.6 ms more.
- What is lost, 0.035% of 297,000 packets, is what the cables themselves lose. No supernode dropped one, and nothing came twice.
- All edges had two supernodes 2.0 seconds after they got the list. In each home all found each other, and talk without leaving it.

## What it costs

| | An edge | A supernode |
|---|---|---|
| Processor when nobody sends, of one core | 0.03% | 0.07% |
| Sent when nobody sends | 2.4 kbit/s | 41.5 kbit/s |
| Memory of its own | 4 MB | 4 MB |
| Work for one packet, few at a time | 23 µs | 12 µs |

The work for one packet is high here, as few come at the same time and each wakes the service. With much traffic they go in bundles, and cost less.

## When something goes wrong

1,000 flows with 20 packets a second each go on all the time. Silent: nothing came for more than 0.3 s.

| What happens | Flows that went silent | Half of them for | At most | Packets lost |
|---|---|---|---|---|
| a 20th supernode comes, all get the new list | 0 | none | none | 66 |
| a supernode is stopped (s8, with 19 edges) | 0 | none | none | 71 |
| it comes back | 0 | none | none | 46 |
| a supernode is killed (s1, with 16 edges) | 272 | 2.5 s | 3.0 s | 12,300 |
| it comes back | 0 | none | none | 33 |
| all four supernodes of asia are killed | 323 | 2.6 s | 3.1 s | 16,624 |
| they come back | 0 | none | none | 100 |
| brazil is cut off from the rest for 8 s | 0 | none | none | 31 |
| the cables of brazil work again | 292 cut, as they must be | 0.3 s | 0.5 s | 43 |
| 5 homes lose the internet for 5 s | 0 | none | none | 17 |
| they have it again | 312 cut, as they must be | 0.2 s | 0.3 s | 30 |
| the boxes of all 35 homes forget who talks (NAT) | 758 | 0.8 s | 1.2 s | 11,311 |
| half of all supernodes are killed at once | 801 | 2.5 s | 3.3 s | 39,435 |
| they come back | 0 | none | none | 121 |

For what comes back, the time is from the moment that the cable works again. Between two of these, the cables lose some 30 to 130 packets by themselves.

```chart
type   = "bar"
title  = "Longest silence, in seconds (lower is better)"
height = 300
x      = ["One killed", "A region dead", "Cables back", "Homes back", "NAT forgets", "Half dead"]

[[series]]
name = "seconds"
data = [2.99, 3.09, 0.47, 0.32, 1.16, 3.27]
```

After all of this each edge reached each other one again, all had the address of before, and the ways were as short as at the start.

## When cables between regions are slow or broken

The same flows go on, and after each change that matters each edge sends to each other one again: 9,900 ways. The last column counts, over all supernodes, how many others they reach straight, over one, and over two others.

| What happens | Of 1,000 flows went silent | At most | Straight / over one / over two |
|---|---|---|---|
| Four of the ten cables between regions get slow, 400 ms | 411 | 0.4 s | 252 / 96 / 32 |
| They are fast again | none | none | 348 / 32 / 0 |
| Six of the ten cables break | 487 | 2.6 s | 188 / 128 / 64 |
| They work again | none | none | 380 / 0 / 0 |

- **All ways worked each time, also the 1,600 that need four supernodes.** With four cables left, from Europe to Asia it goes over America and Australia.
- **Slow cables:** from Europe to Asia took 183 ms and not 400. Half of all ways took at most 1.8 ms more than the best there is, and none more than 6.6 ms more. The silence at the start is the longer way itself: what was sent takes that much longer to come.
- **Nothing went in a circle**, and the way back to straight cost no silence.

How it works is in the manual, chapter *Ways over several supernodes*.

## With the relay in the kernel

`make simulate-fast` runs all of this in a container of root, where the supernodes use XDP.

| | In the app | In the kernel |
|---|---|---|
| Packets passed on by the kernel, all ways at once | 0 | 546,393 |
| Passed on by the app | 539,425 | 0 |
| Lost | 0.035% | 0.031% |
| More than the shortest way | 1.3 ms | 1.3 ms |
| 50 TCP connections at once, together | 986 Mbit/s | 969 Mbit/s |
| Longest silence when something goes wrong | 3.3 s | 3.1 s |
| Longest silence when six cables break | 2.6 s | 3.0 s |

## What the simulator found

The first run had the same network and the same faults. Then these were repaired, each with a test:

| | First | Now |
|---|---|---|
| A supernode is stopped on purpose | 2.8 s of silence | none: it tells its edges, and passes packets on for another second |
| A whole region dies, with both supernodes of an edge | 5.9 s | 3.1 s: it asks all again, and takes the first that answers |
| Half of all supernodes die at once | 8.1 s | 3.3 s |
| An edge had to go to a far supernode | it stayed there for up to a minute | back within seconds |
| A supernode starts, and does not know yet where all are | it took edges at once | it first learns that from the others |

## Speed of one TCP connection

| | Over our network | Without it |
|---|---|---|
| in one home | 1,744 Mbit/s | 59,814 Mbit/s |
| both in the open, one region | 434 Mbit/s | 478 Mbit/s |
| both in the open, far apart | 99 Mbit/s | 159 Mbit/s |
| from home to home, one region | 27 Mbit/s | not possible: NAT |
| from the open to a home far away | 50 Mbit/s | not possible: NAT |
| 50 connections at once, together | 986 Mbit/s | |

In a home the processor is the limit: one edge has one thread. Far apart, one lost packet decides how fast TCP goes, and each test takes five seconds: those numbers differ much from run to run.

## What this does not show

- The kernel's relay runs on virtual cables here, not in the driver of a real network card. That is faster, and needs two real machines to measure.
- All nodes share one machine and one clock. A million edges were not simulated: see [What is built](08_built.md) for the tables at that size.
- Delays are steady here. On the real internet they move.
