# Tests

**Everything that the manual promises has a test that runs the real apps.** All of them clean up after themselves, and leave the running apps alone.

| Command | What it does | Needs |
|---|---|---|
| `make check` | types, rules of writing, and all unit tests, also whole networks in memory | |
| `make test-supernodes` | the new apps in networks of their own: a supernode is killed, the internet goes away, somebody listens on the lines, UDP is blocked and TCP takes over; three minutes | sudo |
| `make simulate` | 20 supernodes and 100 edges on a small internet, in one container; seven minutes | Podman |
| `make simulate-fast` | the same, with packets passed on by the kernel | sudo, Docker |
| `make test-iperf` | iperf3 over one to four supernodes, by the app and by the kernel; three minutes | sudo, Docker |
| `make test-speed` | sizes of packets, many connections, ping while much is sent, processor time, far lines that lose packets. Writes the chapter about speed in the manual; ten minutes | sudo, Docker |
| `make release test-pair` | `hmycelium` of root and of a user, also with the node in Rust; one minute | sudo |
| `make performance` | `hmycelium` beside the node in Rust; twelve minutes | Podman |
