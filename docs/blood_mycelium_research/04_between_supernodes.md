# Between Supernodes

**The kernel can forward our packets itself, in the driver of the network card, before Linux makes anything of them. That is XDP, and it fits: forwarding is one lookup and a new head.**

## What Linux offers

| Way | For us |
|---|---|
| **XDP** | small program in the kernel, at the earliest point. Finds the supernode, changes the head, sends. **Best fit** |
| AF_XDP | gives packets to a program without copies. For when the kernel program becomes too small for what we want |
| DPDK | fastest, but takes the card and whole cores for itself, also when nothing happens. Too heavy for a supernode that does other work |
| Routing by the kernel, with a tunnel | works without code of ours, but cannot check who sent it, and a million routes that change are not what it is for |
| WireGuard between supernodes | safe and simple, but seals each packet again at each step. Ours are sealed already |
| An ordinary program with UDP | works everywhere. We need it in any case, for macOS and where XDP is missing |

The paper on XDP measured on a 100 Gbit/s card, on one core: 24 million packets a second dropped, 43.5 million with DPDK, and 4.8 million in the fastest mode of normal Linux. At a million packets a second XDP had a delay of 7 µs and DPDK 3. At 100 a second XDP had 82 µs, as the card waits with its interrupt: a setting to look at.

## What was measured

Edge, supernode, supernode, edge: four machines as network namespaces on one machine, with the table of a million edges, and a check of the sender on each step.

<!-- mdbooklet:avoid-break-start -->
| | XDP | Plain routing, no table, no check | Ordinary program |
|---|---|---|---|
| there and back, half, µs | 12.5 | 14.1 | 35.6 |
| there and back, slowest 1%, µs | 14.9 | 16.4 | 44.4 |
| there and back, slowest 0.1%, µs | 27 | 23 | 241 |
| processor time for a packet of 110 bytes, whole path, µs | 0.98 | 1.6 | 6.9 |
| packets that arrive each second | 813,000 | 504,000 | 217,000 |
<!-- mdbooklet:avoid-break-end -->

These are from a quiet moment. In a later run, with other work on the machine, the processor time for XDP was between 0.7 and 4.3 µs, and 610,000 to 803,000 packets arrived. So see them as a size, not as an exact number.

There and back passes four supernodes. So one relay adds at most some 3 µs, and most of that is the cable and the two ends.

**The packets each second are a limit of the virtual cables for XDP, not of the relay:** the cores of the supernodes were mostly idle. With everything on one core, sender and receiver too, it was 918,000. From the time for one packet, below, a core of a supernode would do about 3 million, with some 80 ns for a real card. That is calculated.

```chart
type   = "bar"
title  = "Processor time to relay one packet, ns (lower is better)"
height = 300
x      = ["Range in the address", "Own table", "Table of the kernel"]

[[series]]
name = "without check of the sender"
data = [108, 183, 311]

[[series]]
name = "with check"
data = [158, 246, 363]
```

- **The table of the kernel is slow when it is large**: 200 ns for a lookup in a million rows, as it goes to memory several times. One of our own, with six edges in each 64 bytes, needs about 90. Of a million edges 2,378 found no room in it; they go in the small table beside it.
- **The check costs about 60 ns.** Each link has a key, and the head a short proof made with it (SipHash). Without it anybody could send packets into the network in the name of a supernode.
- **Changes are no problem**: 1.3 million rows a second can be changed while it runs, and a full table is there in 0.1 to 0.35 seconds.

## What has to change for it

**The kernel cannot look inside QUIC.** Between supernodes today everything is in one encrypted stream, also the addresses. For XDP the head has to be outside it. So data goes in plain UDP with its own head, and QUIC stays beside it, on the same port, for everything else.

- What is in the packets stays sealed from edge to edge.
- The addresses in the head are covered with the key of the line, so who listens there does not see who talks. That costs about 260 ns for each packet: see [What is built](08_built.md).
- Packets can then be lost or come twice, as on any network. TCP and our messages handle that.

It works on Linux only, and needs root once, at the start. Most cards for servers support it; rented virtual machines differ, and there the ordinary program does the work. That one can become faster too, by taking many packets at once (GSO): not tried here.
