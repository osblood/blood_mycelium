# What is built

**Two services, `hmycelium_edge` and `hmycelium_supernode`. They work together on one machine, each in a network of its own. Since 1 January 2027 they are installed on one machine, for two users, and the old `hmycelium` is not touched.**

| Library | What it does |
|---|---|
| `edge_seal` | who a node is, and the seal between two |
| `fast_relay` | the fast router: its rules in Blood and in the kernel |
| `supernode_net` | what an edge and a supernode do, without sockets, so that whole networks run in one test |
| `node_program` | what both services share: socket, clock, what they keep, the list |

## Try it

```bash
make supernodes             # builds both
make test-supernodes        # needs sudo
make simulate               # 20 supernodes and 100 edges in one container, seven minutes
make simulate-fast          # the same as root, with the relay in the kernel
make test-iperf             # iperf3 over the interface, over one to four supernodes
```

How to use them is in the manual, chapters *Start*, *Your machine: the edge* and *A supernode*. They are Hero services as all others: methods with a schema, called through hero_router, and run by hero_proc.

## What an edge does

1. It calls on its own network, over IPv6 and IPv4, and measures how far each supernode is.
2. It makes a link with the closest one and with the next. It signs a row: "I am at 2".
3. A packet for somebody on the same network goes straight. Else it goes to the supernode.
4. When a supernode is silent for 2.6 seconds, the second one takes over. One that stops on purpose says so, and then nothing is silent.
5. When both are gone, it asks all others, and takes the first that answers.
6. Is it far from home after that, it asks the closer ones every five seconds, and goes back.

## Ways over several supernodes

Two supernodes that do not reach each other, or only slowly, use one or two others on the way, so at most four. How it works, and what it cannot do, is in the manual, chapter *Ways over several supernodes*. What it costs, in a test without sockets:

| | 100 supernodes | 200 | 400 |
|---|---|---|---|
| All is well: messages a second from each | 123 | 248 | 498 |
| The internet falls in two halves, and 4 supernodes reach both: until each reaches each again | 1.6 s | 1.6 s | 1.6 s |
| Messages from each in that time | 360 | 711 | 1,437 |
| After that, a second, from each | 107 | 212 | 426 |
| And from each of the 4 in the middle | 183 | 493 | 1,594 |

So it grows with the number of supernodes, and not with its square. The four in the middle also carry all packets between the halves: with so few, those are the limit.

400 random networks were tested, with cables of all lengths, and with cables that break and heal: each way was found, and no packet went in a circle.

## How fast an edge is

With `iperf3`, one TCP connection, two edges in containers that reach each other straight:

```chart
type = "bar"
title  = "One TCP connection between two edges, Gbit/s (higher is better)"
height = 300
x      = ["One packet at a time", "In pieces, one thread", "In pieces, two threads"]

[[series]]
name = "Gbit/s"
data = [1.8, 15.7, 19.3]
```

**Encryption was never what made it slow.** It was 6% of the work. Nearly 90% was Linux, which handled each packet apart: once at the interface and once at the network.

1. **Pieces.** Linux now gives the edge up to 64 KB of one connection at once, and the edge cuts it in packets, as a network card does. Packets that leave go to Linux together, and what comes in is put together again. On the network nothing changed: each packet is as before, and sealed by itself. An older Linux, or a card that cannot do it, still gets them one by one.
2. **Threads.** After that, encryption and the code around it were two thirds of the work. So it is now done by two threads, when there are 24 packets or more at once. A thread gives each packet its number first, and looks for repeats afterwards, so the rules of the seal are the same.

Four threads gave nothing more, and less on a busy machine: the first one waits for the slowest.

## What was tested

Twenty supernodes and a hundred edges together, with all that can go wrong: [Simulated](09_simulated.md).

TCP and UDP with `iperf3` over the interface, between containers: [iperf3](10_iperf.md).

With the real apps, on one machine:

| Test | Result |
|---|---|
| Three edges in one house, no internet, one starts again | it finds the others in about a second |
| A supernode is killed while two edges talk | they go on after 1.8 to 2.7 s, in eight runs |
| Internet is away and comes back | all have two supernodes again after about 7 s |
| A list of who may come in, changed while it runs | who is on it comes in, another one does not. Taken off it, that one is out at once |
| Listening on the lines | no text, no address and no key is seen there. On the machine itself they are seen, so the test does look |
| A new list with a third supernode, while two edges talk | no packet is lost |
| Both under hero_proc, and called as JSON through hero_router | they start, keep their settings and key, and leave nothing when they stop |
| Kernel and app, 200,000 packets, right and wrong ones | the same decision each time |

In a simulation:

| Test | Result |
|---|---|
| An edge moves to a closer supernode | no packet is lost |
| A network that loses 15%, with supernodes that stop and start, 60 different runs | all supernodes agree at the end |
| A supernode that lies | refused |

## The addresses are hidden

**Who listens on the line to a supernode, or between two, does not see which addresses talk.** The head of each packet is covered with the key of that line: both addresses, and the number of the session. Each supernode takes the cover off, looks where it goes, and puts on that of the next line.

What it costs, in the kernel for one packet, without looking in the tables:

```chart
type = "bar"
title  = "Processor time for the head of one packet, ns (lower is better)"
height = 300
x      = ["Checked only, as before", "Addresses covered", "And the session number (chosen)", "The same with ChaCha20"]

[[series]]
name = "ns"
data = [65, 192, 324, 397]
```

For the whole work of a supernode, one packet went from about 0.34 to 0.59 µs: some 1.7 million packets a second on one core. The machine was busy, so these are the best of many runs.

It still shows:

- the IP addresses of the machines, how much they send, and when;
- the sealed part. It is the same bytes on each line, so who listens in two places can see that a packet is the same one;
- on your own network, where packets go straight: there the head is open.

A supernode itself sees the addresses, as it has to know where to send.

## At full size

| One supernode | |
|---|---|
| Links with 4,000 others | made in 3.5 s, with the work of both sides |
| An edge comes: tell 4,000 others | 3.8 ms of work, 1 MB |
| Work of 4,000 links when nothing happens | less than 0.1% of a core, without the messages that come in |
| A million homes into the kernel | 0.5 s. 200,000 of them were asked for, and all were found |
| Signed rows taken in | 8,000 each second |

## What is not good yet

- **A supernode that starts has to check a million signatures: about two minutes on one core** (calculated). More cores, or keeping the table on disk, makes that short.
- **Whether XDP is faster than the app on real network cards was not measured.** Between containers the app is often faster, as Linux hands it up to 64 packets as one piece: see [iperf3](10_iperf.md).
- The supernode does its work in the app with one thread.
- In a container, Linux lets packets of XDP wait unless the other end of the virtual cable has a program too: run `hmycelium_supernode cable NAME` on the machine.
- The kernel does IPv4 between supernodes. Over IPv6 the app does it, and that was not tested with real sockets.
- Anybody can connect to a supernode. There is no list of edges.
- Messages between services, as the old `hmycelium` has them, are not in the edge. Programs use normal IPv6 over its interface.
- Not tested: two real machines, real network cards, and real home routers.
