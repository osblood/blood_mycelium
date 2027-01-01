# The node of before: hmycelium

**`hmycelium` is another app, for another network: the public Mycelium network.** It was there first. The other apps of Hero OS reach other Heroes over it, and it stays until they use the new network. The pages from here on are only about this one.

<!-- mdbooklet:image width="100%" align="center" caption="In this network each node can be the one on the way. There are no supernodes" -->
![A sealed packet goes from machine to machine, over a node that cannot read it](svg/11_first_network.svg)

## Which one do I want

<!-- mdbooklet:avoid-break-start -->
| | The new network | hmycelium |
|---|---|---|
| Apps | `hmycelium_edge`, `hmycelium_supernode` | `hmycelium` |
| Addresses | `600::/7` | `400::/7` |
| Who is in it | only your machines | everybody with a Mycelium node, also one in Rust |
| Who passes packets on | the supernodes on your list | every node on the way |
| On the way, who talks with whom is | hidden from the line, seen by the supernode | seen by every node on the way |
| When a key is stolen later, what was recorded before | stays closed | can be read |
| One TCP connection between two machines, in the same test | [19 Gbit/s](08_measured.md) | 0.9 Gbit/s |
| Messages between apps | no | yes |
| Used by the router of Hero OS | not yet | yes |
<!-- mdbooklet:avoid-break-end -->

Both can run on one machine. They have different addresses, interfaces and ports.

## Beside the node in Rust

`hmycelium` is a small node for the Mycelium network, and works together with the one in Rust: as neighbours, and as the two ends. It does not have all that the Rust one has: no private networks, no proxies, names or gateway for web pages, and no screens. On a Mac it does messages only.

blood_router has a node of this network inside, with a key of its own. So a machine with both apps has two addresses in it.
