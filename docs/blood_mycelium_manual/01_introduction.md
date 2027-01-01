# Introduction

**blood_mycelium joins machines in one encrypted IPv6 overlay network.** Each machine gets a stable IPv6 address of its own in `400::/7`, wherever it stands: at home, in a data centre, or behind a NAT router. Nodes discover paths to each other automatically — even across intermediate relays — and no node in between can read what is sent.

> **Part of Hero OS.** [Hero OS](https://bloodos.twin.tf/hero-os/) is all our apps together: one place to work for people and agents, on a machine that is yours. `hmycelium` is one of them. It is the network by which Heroes find each other.

It is a compact node for the Mycelium network written in Blood. It speaks the same wire protocol as the Rust Mycelium node, byte for byte, so both implementations participate seamlessly in one network.

<!-- mdbooklet:image width="100%" align="center" caption="A sealed packet travels from machine A to machine B over an intermediate node C that cannot decrypt it" -->
![A sealed packet goes from machine to machine, over a node that cannot read it](svg/01_network.svg)

## Core vocabulary

<!-- mdbooklet:avoid-break-start -->
| Term | Meaning |
|---|---|
| **node** | The `hmycelium` app running on one machine |
| **key** | 32-byte X25519 public key (64 hex digits) identifying a node; its secret half never leaves the machine |
| **address** | An IPv6 address in `400::/7` (starts with `4` or `5`) derived from the public key via BLAKE3 |
| **link** | A direct TCP or QUIC connection between two neighbouring nodes |
| **way (route)** | The next-hop link a packet takes to reach a destination node |
| **interface** | A Linux TUN virtual network device (`myc0`) that lets every standard program use the overlay |
<!-- mdbooklet:avoid-break-end -->

## System overview

```mindmap
# blood_mycelium
- Identity
  - X25519 keypair (secret.key)
  - BLAKE3 IPv6 in 400::/7
  - Dedicated /64 per node
- Overlay Links
  - TCP and QUIC peers
  - Local LAN discovery
  - Babel routing (RFC 8966)
- Access Surfaces
  - Linux TUN interface (myc0)
  - Encrypted topic messages (up to 16 MiB)
  - OpenRPC service (network domain)
  - Embedded Blood library (mycelium_node)
- Operations
  - hmycelium CLI
  - Status, peers, routes, traffic
  - Per-packet AES-256-GCM sealing
```

## What you can do with it

- **Use the overlay from any program** via the Linux TUN interface (`ssh`, browsers, databases, `ping6`): see [The Interface](03_interface.md).
- **Send reliable encrypted messages** up to 16 MiB with request/reply topics — no interface and no root required: see [Messages](04_messages.md).
- **Manage and automate nodes via RPC** through `hero_router` on domain `network`: see [Methods](05_methods.md).
- **Embed a full node in Blood apps** directly with `lib/mycelium_node`: see [The Library](07_the_library.md).

## Current maturity

Recorded on 30 December 2026:

<!-- mdbooklet:avoid-break-start -->
| Verified working | Not yet ready, or use with care |
|---|---|
| Root and non-root nodes on Linux with TUN interfaces and multi-hop relays | Multi-day soak tests across geographically distant hosts under sustained load |
| Interoperability with the Rust Mycelium node in both directions over TCP and QUIC | Independent third-party audit of the cryptography glue and C code |
| Encrypted messages up to 16 MiB, replies, and restarts | Private networks, proxies, and gateways: see [What Differs](10_what_differs.md) |
| Linux TUN interface (`myc0`) | macOS: built for messaging only (no TUN interface yet) |
<!-- mdbooklet:avoid-break-end -->
