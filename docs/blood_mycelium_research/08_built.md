# What is built

**Two apps, `hmycelium_edge` and `hmycelium_supernode`. They work together on one machine, each in a network of its own. They are not installed anywhere yet, and the old `hmycelium` is not touched.**

| Library | What it does |
|---|---|
| `edge_seal` | who a node is, and the seal between two |
| `fast_relay` | the fast router: its rules in Blood and in the kernel |
| `supernode_net` | what an edge and a supernode do, without sockets, so that whole networks run in one test |
| `node_program` | socket, clock, files |

## Try it

```bash
make supernodes             # builds both
make test-supernodes        # a minute, needs sudo

hmycelium_supernode key --secret s1.secret      # its key and address; makes the secret
hmycelium_supernode run --secret s1.secret --list supernodes.txt --fast eth0
hmycelium_edge run --secret my.secret --list supernodes.txt
```

`supernodes.txt` has one supernode on a line: number, key, endpoint, area. Without a list an edge only finds others on its own network.

```text
1 9f3c... 203.0.113.7:9660 europe
2 51ab... 198.51.100.4:9660 asia
```

## What an edge does

1. It calls on its own network, and measures how far each supernode is.
2. It makes a link with the closest one and with the next. It signs a row: "I am at 2".
3. A packet for somebody on the same network goes straight. Else it goes to the supernode.
4. When a supernode is silent for 2.6 seconds, the second one takes over.

## What was tested

With the real apps, on one machine:

| Test | Result |
|---|---|
| Three edges in one house, no internet, one starts again | it finds the others in about a second |
| A supernode is killed while two edges talk | they go on after 1.8 to 2.7 s, in six runs |
| Internet is away and comes back | all have two supernodes again after 6.6 s |
| A list of who may come in | who is on it comes in, another one does not |
| Listening between the edges | the text is not seen there, and it is seen on the machine that sends it |
| Kernel and app, 200,000 packets, right and wrong ones | the same decision each time |

In a simulation:

| Test | Result |
|---|---|
| An edge moves to a closer supernode | no packet is lost |
| A network that loses 15%, with supernodes that stop and start, 60 different runs | all supernodes agree at the end |
| A supernode that lies | refused |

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
- **We do not know yet whether XDP is faster in the whole path.** There and back took 175 to 277 µs with the kernel, and 123 to 261 µs with the app. One TCP connection had 394 to 584 Mbit/s with the kernel, and 541 to 1,355 with the app. Large builds of others ran on the machine during some of these tests, so the numbers cannot be compared. It has to be measured again on a quiet machine, and with real cards.
- The edge is one thread, and seals one packet at a time. So it is probably the edge that limits the speed.
- In a container, Linux lets packets of XDP wait unless the other end of the virtual cable has a program too: run `hmycelium_supernode cable --at NAME` on the machine.
- The kernel does IPv4 between supernodes. Over IPv6 the app does it, and that was not tested with real sockets.
- Anybody can connect to a supernode. There is no list of edges.
- Who listens between supernodes sees which addresses talk, and when.
- Not tested: two real machines, real network cards, and edges behind a home router.
