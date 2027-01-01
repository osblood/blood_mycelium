# blood_mycelium

**One encrypted network between machines.** Every machine gets an IPv6 address of its own that belongs to its key. The nodes find the way to each other, also over others, and nobody between can read what is sent.

It is a small node for the network of Mycelium, written in Blood: it speaks the same protocol, and works together with the public nodes.

| Part | What it is |
|---|---|
| `lib/mycelium_node` | the node as a library: links, ways, messages, the network interface. For every program in Blood |
| `server` | `hmycelium`: the node as a service, with its command line |
| `services/blood_mycelium` | what other programs can call |
| `integration_test/pair.sh` | nodes of root and of a user on one machine, tested for real |
| `edge`, `supernode` | **the new network**, two services, installed on our first machine since 1 January 2027: `hmycelium_edge` and `hmycelium_supernode`. It does not work together with Mycelium. See [how it works](docs/blood_mycelium_manual/03_how_it_works.md) and [what is built](docs/blood_mycelium_research/08_built.md) |
| `simulator` | 20 supernodes and 100 edges in one container, driven by hflow: [what it found](docs/blood_mycelium_research/09_simulated.md) |
| `performance_test/run.py` | how fast two nodes are, beside the Rust program: near, with three cores each, and far apart |

```bash
make run                      # build, install, start under hero_proc
hmycelium status                 # the key and address of this machine
hmycelium ping <key or address>  # a message there and back
hmycelium set interface myc0   # a network interface for all programs (root, or see the manual)
make test                     # unit tests
make release test-pair        # root and you, with interfaces; needs sudo
make test-supernodes          # the new network, on this machine; needs sudo
make simulate                 # 20 supernodes and 100 edges on a small internet, in one container; seven minutes
make simulate-fast            # the same as root, with the relay in the kernel (XDP); needs sudo
make test-speed               # sizes of packets, many connections, far lines that lose packets; writes the chapter about speed of the manual; needs sudo
make test-iperf               # iperf3 (TCP, UDP) over the tun interface, over one to four supernodes, in containers; needs sudo
make performance              # how fast it is, beside the Rust program; needs Podman
```

It needs Blood 0.0.29 and OpenSSL 3; on a Mac `brew install openssl@3`, and `make` puts it where the build finds it. The interface works on Linux only.

The manual, for who uses it: [docs/blood_mycelium_manual](docs/blood_mycelium_manual/01_introduction.md). For who builds on it: [docs/blood_mycelium_specs](docs/blood_mycelium_specs/01_overview.md).

License: Apache 2.0, see `LICENSE` and `NOTICE`.
