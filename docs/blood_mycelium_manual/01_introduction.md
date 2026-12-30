# Introduction

**blood_mycelium joins machines in one encrypted network.** Each machine gets an IPv6 address of its own, wherever it stands: at home, in a data centre, behind a router. The nodes find the way to each other by themselves, also over others, and no node between can read what is sent.

It is a small node for the network of Mycelium, written in Blood. It speaks the protocol of the Rust program, byte for byte, so both kinds are in one network.

![A sealed packet goes from machine to machine, over a node that cannot read it](svg/01_network.svg)

| Word | Means |
|---|---|
| **node** | this program on one machine |
| **key** | 32 bytes, written as 64 hex digits: the name of a node. Its other half, the secret key, stays on the machine |
| **address** | an IPv6 address that begins with `4` or `5` (`400::/7`), calculated from the key |
| **link** | a connection between two nodes, over TCP or QUIC |
| **way** | over which link a packet goes to reach a node |
| **interface** | a network card made of software (TUN): with it every program can use the network |

## What you can do with it

- **With the interface**, any program reaches another machine by its address: `ssh`, a browser, a database. See [The Interface](03_interface.md).
- **With messages**, a program sends up to 16 MiB to a node, and gets an answer. This needs no interface and no root. See [Messages](04_messages.md).
- **As a library**, a program in Blood is a node itself. See [The Library](06_the_library.md).

## How far it is

It is new. This is what was seen to work, on 30 December 2026:

| Works | Not yet, or with care |
|---|---|
| nodes of root and of a user on one machine, with interfaces, over a third node too | two machines in different places, under load, for days |
| together with the Rust node, both ways over the interface | nobody has reviewed the cryptography or the C code |
| messages up to 16 MiB, answers, a new start | private networks, and more: see [What Differs](09_what_differs.md) |
| the interface on Linux | macOS: made for messages only, and not tried |
