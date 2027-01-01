# Introduction

**Blood Mycelium joins your machines in one private network, wherever they are.** Each machine gets an address of its own, for ever: at home, in an office, or in a data centre. What your apps send is sealed on your machine, and only the other machine can open it.

> **Part of Hero OS.** [Hero OS](https://bloodos.twin.tf/hero-os/) is all our apps together: one place to work for people and agents, on a machine that is yours. Blood Mycelium is the network between those machines.

## Why we made it

Once every computer on the internet could call every other one. Today your laptop sits behind the box of your provider, and your server behind a firewall. You want to open a file at home while you are on a train. For that you need a cloud, or a company between the two that you must trust.

We had a network for this already, Mycelium. In it every node on the way sees who talks with whom. And who steals a key later can open what was recorded before. In the new network of this book that is not so: who listens on a line between supernodes does not see which addresses talk, and the secret that seals your packets is new each time.

## What it does

- **Reach your home server from anywhere**, also when it is behind a router that lets nobody in.
- **Use the apps that you have:** `ssh`, a browser, a database, a shared folder. They only see an address (IPv6).
- **Keep working when the internet is away:** machines in one building find each other, and talk straight.
- **Decide who may come in**, by their address. Nobody can use the address of another one.

<!-- mdbooklet:image width="100%" align="center" caption="Edges are your machines. Supernodes bring packets from one to the other, and cannot read them" -->
![Edges and supernodes](svg/01_network.svg)

## How it fits together

<!-- mdbooklet:image width="100%" align="center" caption="What is on each machine, and what is between them" -->
![From an app, over the edge and a supernode, to an app on another machine](svg/parts.svg)

1. Your app sends to an address, as it always does. Linux gives that to the interface.
2. The edge on your machine seals it for the other machine.
3. On the same network it goes straight. From elsewhere it goes over one or two supernodes, and over up to four when a part of the internet is broken or slow.
4. The edge on the other side opens it, looks who it came from, and gives it to the app there.
5. Each edge keeps its secret key and the list of who may come in, in a folder on its own machine. No server has a copy.

These are the words of this book:

<!-- mdbooklet:avoid-break-start -->
| Word | What it is |
|---|---|
| **edge** | the app `hmycelium_edge`, on each machine that is in the network |
| **supernode** | the app `hmycelium_supernode`, on a few machines that all others can reach. It passes sealed packets on |
| **address** | where an edge is reached, such as `6c4:a1b2:...`. It begins with 6 or 7 (the range is `600::/7`), is made from the keys of that edge, and never changes |
| **key** | the secret of an edge. It never leaves the machine |
| **interface** | what your apps see: a network card that is not a real one, such as `sn0` |
| **the list** | which supernodes there are, and their keys. All machines have the same one |
<!-- mdbooklet:avoid-break-end -->

More in [How it works](03_how_it_works.md).

## What makes it different

- **The address is made from the key.** No provider and no server hands it out. Take the laptop to another country: same address.
- **Nobody can be you.** An address that does not fit its keys is refused, so a list of addresses is enough to say who may come in.
- **Who passes packets on cannot read them.** A supernode sees which addresses talk, and not what they say.
- **When a supernode stops, another one takes over.** An edge always has a second one ready. In our test with 20 supernodes on one machine it was silent for 2.2 to 2.9 seconds.
- **One connection is fast:** 19.3 Gbit/s straight and 7.5 over two supernodes, between two containers on one machine. Between real machines your line is the limit. [All numbers](08_measured.md).

Others do other things better. WireGuard, from which we took the kind of handshake, was reviewed by many people, and runs on far more systems. Our older Mycelium has messages between apps, and was used for years.

## How far it is

On 1 January 2027 the network runs on our first machine, with two supernodes and two edges.

<!-- mdbooklet:avoid-break-start -->
| Works, and is tested | Not yet |
|---|---|
| everything in this book, on Linux | between real machines over the internet. All tests ran on one machine, also those with 20 supernodes and 100 edges |
| supernodes that die, cables that break, routers that forget | a review of the encryption by somebody from outside |
| building it on a Mac, with all unit tests | a network interface on a Mac |
| the list of supernodes as a file | the list on the Blood ledger, where the supernodes decide together about a new one |
<!-- mdbooklet:avoid-break-end -->

**There is an older app too: `hmycelium`.** It is in the public Mycelium network, and the other apps of Hero OS still use that one. The two networks do not meet, and can run on one machine. It has its own part, from [The node of before](11_first_node.md) on.

## Where to go

| You want to | Read |
|---|---|
| put a machine in the network | [Start](02_start.md) |
| understand what happens with your packets | [How it works](03_how_it_works.md), [Ways over several supernodes](04_ways.md) |
| decide who may come in, or make the interface without root | [Your machine: the edge](05_edge.md) |
| run a supernode | [A supernode](06_supernode.md) |
| know who can see what | [Safety](07_safety.md) |
| know how fast it is | [How fast it is](08_measured.md) |
| repair something | [When it fails](09_when_it_fails.md) |
| know what is missing | [What is not there](10_not_there.md) |
| use the older app | [The node of before](11_first_node.md) |
