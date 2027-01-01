# Introduction

**Blood Mycelium joins your machines in one private network, wherever they are.** Each machine gets an IPv6 address of its own, for ever: at home, in an office, or in a data centre. Your apps use it as any other network. What they send is sealed on your machine, and only the other machine can open it.

> **Part of Hero OS.** [Hero OS](https://bloodos.twin.tf/hero-os/) is all our apps together: one place to work for people and agents, on a machine that is yours. Blood Mycelium is the network between those machines.

<!-- mdbooklet:image width="100%" align="center" caption="Edges are your machines. Supernodes bring packets from one to the other, and cannot read them" -->
![Edges and supernodes](svg/01_network.svg)

## What you can do with it

- **Reach your home server from anywhere**, also when it is behind a router that lets nobody in.
- **Use the apps that you have:** `ssh`, a browser, a database, a shared folder. They only see an address.
- **Keep working when the internet is away:** machines in one building find each other, and talk straight.
- **Decide who may come in**, by their address. Nobody can use the address of another one.

## The words

<!-- mdbooklet:avoid-break-start -->
| Word | What it is |
|---|---|
| **edge** | the app `hmycelium_edge`, on each machine that is in the network |
| **supernode** | the app `hmycelium_supernode`, on a few machines that all others can reach. It passes sealed packets on |
| **address** | where an edge is reached, such as `600:a1b2:...`. It is made from the keys of that edge, and never changes |
| **key** | the secret of an edge. It never leaves the machine |
| **interface** | what your apps see: a network card that is not a real one, such as `sn0` |
| **the list** | which supernodes there are, and their keys. All machines have the same one |
<!-- mdbooklet:avoid-break-end -->

## Which page do you need

| You want to | Read |
|---|---|
| put a machine in the network | [Start](02_start.md) |
| understand what happens with your packets | [How it works](03_how_it_works.md) |
| decide who may come in, or make the interface without root | [Your machine: the edge](05_edge.md) |
| run a supernode | [A supernode](06_supernode.md) |
| know who can see what | [Safety](07_safety.md) |
| know how fast it is | [How fast it is](08_measured.md) |
| repair something | [When it fails](09_when_it_fails.md) |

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
