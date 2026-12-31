# How It Works

**An address is made from a key, ways are told from neighbour to neighbour, and only the two ends can open a packet.**

<!-- mdbooklet:image width="72%" align="center" caption="One task handles incoming links, TUN interface packets, local discovery, and timers behind a single state lock" -->
![One task does all that comes in](svg/02_inside.svg)

## Address

The secret key is 32 random bytes, the key belongs to it (X25519). The address is a hash of the key (BLAKE3), put in `400::/7`. Its first 64 bits are the net of the node, and all addresses in that net lead to it. So nobody hands out addresses, and nobody can choose the one of somebody else.

## Ways

Neighbours say hello every 20 seconds and measure how long an answer takes. That time is the cost of the link. Each node tells its neighbours which nodes it can reach and at what cost, and everybody takes the cheapest way. The rules are those of Babel (RFC 8966), which keep packets from going round in circles, also while ways change.

A way that is not known is asked for, for 15 seconds. A link that says nothing for 43 seconds is dropped.

## Packets

The two nodes at the ends have one secret together (X25519). With it each packet is sealed with AES-256-GCM. Around it stand, in the open, the two addresses and how many nodes it may still pass. A node on the way reads those, and passes the packet on.

When a packet cannot go on, that node tells the sender, sealed too. The sender opens it, looks whether the packet was really its own, and gives the machine a normal ICMP error.

## Messages

A message is sent in parts of 1300 bytes. The other side confirms each part, and what is not confirmed is sent again. How many parts are under way grows as long as nothing is lost. At the end a hash of the whole is compared.

## Inside the program

One task does everything that comes over the links and from the interface. Who sends, does that at once on its own task. They share one state, behind one lock. More processor cores make it no faster today: see [Measured](09_measured.md).
