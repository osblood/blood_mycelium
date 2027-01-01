# Summary

**Keep the fixed address of each edge, and let every supernode know where all edges are. With a million edges and 4,000 supernodes this is small: about 34 MB of memory and 0.2 Mbit/s of updates on each supernode.**

<!-- mdbooklet:image width="92%" align="center" caption="A packet passes two supernodes when all is well: every supernode can reach every other one directly. Over up to four when that is broken or slow" -->
![The path of a packet between two edges](svg/01_path.svg)

**It was built after this research: see [What is built](08_built.md).**

This research compares two designs, and has a prototype of the parts that decide it.

| Question | Answer |
|---|---|
| Ranges or fixed addresses? | **Fixed addresses.** Ranges save about 90 ns for each packet, and cost a central service and a risk in every whitelist |
| Who knows where an edge is? | Every supernode has the whole table. An edge that moves is known everywhere in about a quarter of a second (calculated) |
| How do supernodes forward to each other? | Directly, in one step. No routing protocol between them |
| Can the Linux kernel do that? | **Yes, with XDP.** The prototype relays a packet in about 0.25 µs of processor time, without waking a program |
| What does it bring? | About 7 times less processor time over the whole path than an ordinary program, and no slow outliers |

## What was not expected

- **The table is the easy part.** Andromeda of Google had to leave the model where everybody knows everything, at some 40,000 virtual machines. There each host needed rows for each pair. Here a supernode needs one row for each edge.
- **Hello messages can cost more than all moves together**: with ten moves a day for each edge 3.5 against 0.2 Mbit/s, when 4,000 supernodes all watch each other each second. So only a few should watch each one.
- **Distance decides how fast it feels, not the relay.** Frankfurt to Singapore and back is more than 150 ms; two relays in the kernel add about 0.01 ms.
- **An address prefix is not safe enough for a whitelist.** See [Two designs](02_two_designs.md): this is so today already, and has to be solved in both designs.

## What is not proven yet

The speed was measured on one machine with virtual cables. Not tested: real network cards, real distances, 4,000 real supernodes, and edges that move while packets flow. The times over distance come from a model.
