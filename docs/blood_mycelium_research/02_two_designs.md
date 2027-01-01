# Two Designs

**In both designs somebody keeps a table of who is where. The question is only who sees that the address changes: everybody, or only the supernodes.**

| | A: network ranges | B: fixed addresses |
|---|---|---|
| Address of an edge | from the range of its supernode; new at each move | from its key; never changes |
| What a supernode needs to forward | the number in the address | a table of all edges |
| What an edge needs to reach somebody | first ask a central service for the address of now | nothing, the address is known |
| When the central service is away | no new connections | there is none |
| Open connections after a move | break, unless both ends repair them | go on |
| Whitelist on an address | wrong after a move, and dangerous | possible, when it is bound to the key |
| Finding the way, measured in the kernel | about 160 ns | about 245 ns |

## Security of A

A range gives the address of somebody who left to somebody else. Whoever has that address in a whitelist then lets in the wrong person. Such a mistake makes no noise.

It can be made safe, by these rules:

1. A whitelist names a **key**, never an address.
2. Each connection proves the key first. The address is looked up after that, and never the reverse.
3. An address is not given out again for a time that is longer than all memories of it.
4. Every firewall, log and program that knows only addresses has to be told of each change.

Rule 4 is the problem. Any program that does it wrong is a hole, and we do not control all programs. So with A we would still need a fixed address for programs to use, and then it is B with more parts.

## Security of B

The address is made from the key, so a whitelist does not change when somebody moves. Three rules are left:

1. **A whitelist names the key, or the whole address, and never the prefix.**
2. A supernode believes that an edge is with another one only when **the edge itself signed it**, with a number that goes up.
3. What is sealed between two edges stays so: a supernode can lose a packet, never read or change it.

### The prefix has only 57 bits of the key

An address has 128 bits, of which 121 come from the key. That is enough. But packets are routed on the first 64 bits, the net of a node, and only **57** of those come from the key.

- To find a key with the same net as one certain person takes about 2^57 tries: years for one fast graphics card (if it does a billion a second, about 4.6).
- To find one that has the same net as **any** of a million edges takes about 2^37: a few minutes on that same card.

From reading the code of today: a node accepts a way to a net from every key whose address is in that net, and takes the sender's key from that way. Somebody with such a key could then send packets in the name of an address in that net. This was read, not tried.

**So the table must hold the whole address and the key, and refuse a second key for a net that it knows.** A whitelist must compare the key. In the new network it is solved by looking up the whole address: see [Keys](05_keys.md).

## Who did it before us

Fixed identity with a changing location is a known split:

- **LISP** (RFC 9300 and 9301) has an identifier for the host, a locator for its router, and a table between them. It warns that forged rows are the danger.
- **HIP** (RFC 8046) has the key as identity. Who moves signs its new address, and the other one checks it before sending much.
- **WireGuard** binds addresses to keys: the same list is its routing table and its access list.
- **Cryptographically generated addresses** (RFC 3972) have the same weakness with 59 bits. They offer to make a key more expensive to find, by a factor of 65,536 for each step.

## Choice

**B.** Its price is one lookup of about 90 ns in a supernode. A has that lookup too, only at a central service and over the internet.

The packet has room for the number of the supernode of the receiver. If one day there are too many edges for every supernode, an edge can put in the number it learned. Then forwarding is as in A, and the address stays fixed.
