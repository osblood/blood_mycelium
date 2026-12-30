# What Differs

**This is the smaller Mycelium: links, ways, the interface and messages.** The Rust program, `my_network`, does more.

| | blood_mycelium | Rust |
|---|---|---|
| links over TCP | yes | yes |
| finding nodes on the local network | yes | yes |
| ways, the same rules | yes | yes |
| the interface on Linux | yes | yes |
| messages with topics and answers | yes | yes |
| macOS | messages only, not tried | yes |
| links over QUIC | no; planned | yes |
| private networks | no | yes |
| proxies, names, gateway for web pages | no | yes |
| screens, metrics, speed test between nodes | no | yes |

A node in Blood and one in Rust can be neighbours, pass on packets for each other, and be the two ends.

**The protocol keeps its own names.** The word `mycelium` in the packet that nodes call each other with, and the ports 9650 and 9651, are part of it.

## With blood_router

blood_router has a node inside too: the same library, `lib/mycelium_node`. So the code exists once, and what is made better here comes to the router with its next build. It uses the messages, and no interface.

It is a node of its own, with its own key: a machine with both programs has two addresses.
