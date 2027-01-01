# Sources

**What others measured and learned. Everything else in this book is our own measurement or calculation, and says which.**

| Source | What we took from it |
|---|---|
| [The eXpress Data Path, CoNEXT 2018](https://courses.grainger.illinois.edu/ece598hpn/fa2023/papers/xdp.pdf) | 24 million packets/s on a core, DPDK 43.5, Linux 4.8; delays of table 1 |
| [Andromeda, Google, NSDI 2018](https://courses.grainger.illinois.edu/ece598hpn/fa2023/papers/andromeda.pdf) | Telling every host everything grows with the square; unstable beyond 40,000 VMs; 84% of pairs never talk; asking when needed solved it |
| [Corrosion, fly.io](https://fly.io/blog/corrosion/) | Thousands of servers, each owns its own rows, spread in seconds. One update made the proxies on all of them hang; now there is one group for each region |
| [Quicksilver, Cloudflare](https://blog.cloudflare.com/introducing-quicksilver-configuration-distribution-at-internet-scale/) | A full copy on thousands of servers, changes collected for 500 ms, everywhere within seconds |
| [Quicksilver v2](https://blog.cloudflare.com/quicksilver-v2-evolution-of-a-globally-distributed-key-value-store-part-1/) | Left the full copy at 5 billion rows: 1 to 20% of the rows was used in a place |
| [RFC 9300](https://www.rfc-editor.org/rfc/rfc9300.html) and [RFC 9301](https://www.rfc-editor.org/rfc/rfc9301.html), LISP | Identifier and locator, and how a wrong row is corrected |
| [RFC 8046](https://www.rfc-editor.org/rfc/rfc8046.html), HIP | A signed new address, checked before much is sent to it |
| [RFC 3972](https://www.rfc-editor.org/rfc/rfc3972.html), addresses from keys | What 59 bits are worth, and how to make a key harder to find |
| [WireGuard](https://www.wireguard.com/) | One list of keys and addresses, for routing and for access |
| [DERP, Tailscale](https://tailscale.com/kb/1232/derp-servers) | An edge picks its relay by delay, and takes the next one when it is away |
| [BPF_PROG_RUN](https://docs.kernel.org/bpf/bpf_prog_run.html) | How to let the kernel make test packets |

## The lesson of fly.io

Their worst outage came from the system that tells every server everything: one update reached the proxies on all servers within seconds, and a fault in them made all of them hang. So:

- a supernode refuses a row it does not understand, and goes on;
- what comes from one supernode is limited, in rows and in speed;
- the kernel goes on forwarding with the last table, also when the program beside it stops.
