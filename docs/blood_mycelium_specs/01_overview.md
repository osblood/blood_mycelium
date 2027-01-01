# For who builds on it

**This book is for people who change Blood Mycelium, or call it from an app.** How to use it is in the Blood Mycelium Manual, and why the new network is as it is in the book *Supernodes: Research*.

| Folder | What is in it |
|---|---|
| `edge`, `supernode` | the two apps of the new network |
| `lib/edge_seal` | keys, addresses, the handshake and the seal; in C the sealing of many packets by several threads |
| `lib/fast_relay` | the head of a packet, its cover, and the relay, in Blood and for the kernel (XDP) |
| `lib/supernode_net` | what edges and supernodes say to each other, without sockets, so that tests run whole networks in memory |
| `lib/node_program` | what both apps share: the socket, the interface, the list, what is kept |
| `server` | `hmycelium`, the node of before |
| `lib/mycelium_node` | that node as a library, which blood_router uses too |

Both new apps are ordinary Hero services: schemas in `services/mycelium_edge` and `services/mycelium_supernode`, called through hero_router.

## Inside hmycelium

![One task does all that comes in](svg/01_inside.svg)

One task does everything that comes over the links and from the interface. Who sends, does that at once on its own task. They share one state, behind one lock.
