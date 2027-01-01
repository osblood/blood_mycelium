# Simulated: 20 supernodes and 100 edges

**The real services, 14 things that happen to them, and 9,900 ways between edges: all of them work, and nothing stays broken.** Written by `make simulate` on 1 January 2027.

Everything runs in one container, without root on the machine: 120 nodes, each in a network of its own, on a small internet with five regions. Flows of hero_reflex start it and go through the steps, over hero_system_sal.

```bash
make simulate        # five minutes. It writes this page again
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
| in one home | 180 | 0.1 ms | 0.8 ms | 0.000% |
| in one region | 1,720 | 10.7 ms | 11.9 ms | 0.037% |
| far apart | 8,000 | 93.4 ms | 161.3 ms | 0.044% |

- **The way over supernodes takes 1.4 ms more than the shortest way there is**, and at most 1.6 ms more.
- What is lost, 0.042% of 297,000 packets, is what the cables themselves lose. No supernode dropped one, and nothing came twice.
- All edges had two supernodes 1.9 seconds after they got the list. In each home all found each other, and talk without leaving it.

## What it costs

| | An edge | A supernode |
|---|---|---|
| Processor when nobody sends, of one core | 0.03% | 0.06% |
| Sent when nobody sends | 2.4 kbit/s | 18.2 kbit/s |
| Memory of its own | 4 MB | 4 MB |
| Work for one packet, few at a time | 24 µs | 12 µs |

The work for one packet is high here, as few come at the same time and each wakes the service. With much traffic they go in bundles, and cost less.

## When something goes wrong

1,000 flows with 20 packets a second each go on all the time. Silent: nothing came for more than 0.3 s.

| What happens | Flows that went silent | Half of them for | At most | Packets lost |
|---|---|---|---|---|
| a 20th supernode comes, all get the new list | 0 | none | none | 77 |
| a supernode is stopped (s3, with 16 edges) | 0 | none | none | 52 |
| it comes back | 0 | none | none | 54 |
| a supernode is killed (s1, with 13 edges) | 217 | 2.0 s | 2.9 s | 9,254 |
| it comes back | 0 | none | none | 55 |
| all four supernodes of asia are killed | 323 | 2.8 s | 3.4 s | 17,724 |
| they come back | 0 | none | none | 87 |
| brazil is cut off from the rest for 8 s | 0 | none | none | 39 |
| the cables of brazil work again | 292 cut, as they must be | 0.3 s | 0.5 s | 36 |
| 5 homes lose the internet for 5 s | 0 | none | none | 33 |
| they have it again | 312 cut, as they must be | 0.2 s | 0.3 s | 35 |
| the boxes of all 35 homes forget who talks (NAT) | 776 | 0.8 s | 1.2 s | 12,758 |
| half of all supernodes are killed at once | 815 | 2.8 s | 3.2 s | 43,909 |
| they come back | 0 | none | none | 103 |

For what comes back, the time is from the moment that the cable works again. Between two of these, the cables lose some 30 to 130 packets by themselves.

```chart
type   = "bar"
title  = "Longest silence, in seconds (lower is better)"
height = 300
x      = ["One killed", "A region dead", "Cables back", "Homes back", "NAT forgets", "Half dead"]

[[series]]
name = "seconds"
data = [2.94, 3.4, 0.48, 0.33, 1.18, 3.25]
```

After all of this each edge reached each other one again, all had the address of before, and the ways were as short as at the start.

## What the simulator found

The first run had the same network and the same faults. Then these were repaired, each with a test:

| | First | Now |
|---|---|---|
| A supernode is stopped on purpose | 2.8 s of silence | none: it tells its edges, and passes packets on for another second |
| A whole region dies, with both supernodes of an edge | 5.9 s | 3.4 s: it asks all again, and takes the first that answers |
| Half of all supernodes die at once | 8.1 s | 3.2 s |
| An edge had to go to a far supernode | it stayed there for up to a minute | back within seconds |
| A supernode starts, and does not know yet where all are | it took edges at once | it first learns that from the others |

## Speed of one TCP connection

| | Over our network | Without it |
|---|---|---|
| in one home | 1,091 Mbit/s | 50,438 Mbit/s |
| both in the open, one region | 419 Mbit/s | 478 Mbit/s |
| both in the open, far apart | 72 Mbit/s | 178 Mbit/s |
| from home to home, one region | 37 Mbit/s | not possible: NAT |
| from the open to a home far away | 53 Mbit/s | not possible: NAT |
| 50 connections at once, together | 888 Mbit/s | |

In a home the processor is the limit: one edge has one thread. Far apart, one lost packet decides how fast TCP goes, and each test takes five seconds: those numbers differ much from run to run.

## What this does not show

- **The supernodes pass packets on in the program here, not in the kernel.** XDP needs root on the machine. `make test-supernodes` tests that, with three of them.
- All nodes share one machine and one clock. A million edges were not simulated: see [What is built](08_built.md) for the tables at that size.
- Delays are steady here. On the real internet they move.
