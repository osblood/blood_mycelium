# The network of supernodes

**A new network of our own, made of two services: `hmycelium_edge` on every machine, and `hmycelium_supernode` on a few that pass packets on.** It does not work together with Mycelium, and runs beside `hmycelium` without touching it. Since 1 January 2027 it is installed on our first machine, for two users: two supernodes and two edges. Between real machines it was not tried yet.

## The two apps

| App | Where | What it does | Network interface (tun) |
|---|---|---|---|
| `hmycelium_edge` | on every machine | has the address, seals and opens | yes, when you want one |
| `hmycelium_supernode` | on a few that all can reach: the core | passes sealed packets on | never |

Must a machine with a supernode be reached by apps too? Then run `hmycelium_edge` beside it.

## Start

```bash
make supernode-run      # on a machine that all can reach: build, install, start under hero_proc
make edge-run           # on every other machine
```

Each makes a key the first time, in `~/hero/var/mycelium_edge/secret.key` or `~/hero/var/mycelium_supernode/secret.key`. The address in `600::/7` belongs to that key. Lose the key, and the address is gone.

### Two users on one machine

Each user can have both apps, with keys and addresses of their own. Two things differ for the second user:

- **The supernode needs another port:** `hmycelium_supernode set port 9662`. Not 9661, which edges use to find each other. The list has one line for each supernode, with the same IP address and its own port.
- **Only one edge gets a network interface.** Two would both claim the route to `600::/7`. The other edge can send a ping with `hmycelium_edge ping`, but does not answer one: nothing stands behind it.

## The list of supernodes

All have the same list, and it says whom to trust. Until the Blood ledger holds it, it is a file with one supernode on a line: number, key, endpoint, area.

```text
1 9f3c...  203.0.113.7:9660    europe
2 51ab...  [2001:db8::7]:9660  asia
```

`hmycelium_supernode status` shows the key. Give the file to each node:

```bash
hmycelium_supernode supernodes list.txt
hmycelium_edge supernodes list.txt
```

It is used at once and kept. Links with supernodes that are still on it stay up. A supernode that is not on the list does nothing, and says so in its `status`.

## The edge

```bash
hmycelium_edge status               # key, address, supernode; exit code 1 when something is wrong
hmycelium_edge supernodes           # how far each one is
hmycelium_edge ping 600:...         # there and back
hmycelium_edge set interface sn0    # a network interface for all programs; needs root
```

For an edge that does not run as root, root makes the interface once:

```bash
sudo hmycelium_edge interface make sn0 USER ADDRESS
```

| Setting | At first | |
|---|---|---|
| `on` | on | |
| `port` | 0 | 0: it takes a free one |
| `discovery` | on | finds machines on the own network, also without internet. It calls over IPv6 and IPv4, on UDP 9661 |
| `interface` | none | `-` takes it away |
| `allow_all` | on | off: only who is on the list may talk with this machine |

### Who may talk with this machine

```bash
hmycelium_edge allow 600:...        # first the list
hmycelium_edge set allow_all off    # then only these. An empty list lets nobody in
hmycelium_edge refuse 600:...       # out again, at once
```

The list counts both ways, and for whole addresses. Nobody can take the address of another one: for that they need its key.

## The supernode

It needs its port, UDP 9660, open to all.

```bash
hmycelium_supernode status          # how many machines and supernodes it has
hmycelium_supernode supernodes      # how far each other one is, and over whom it is reached
hmycelium_supernode find 600:...    # at which supernode a machine is
hmycelium_supernode traffic         # what was passed on, and what was refused
hmycelium_supernode set fast eth0   # the kernel passes packets on (XDP); Linux, needs root
```

With `fast` in a container, run `hmycelium_supernode cable NAME` on the machine too, for the other end of its virtual cable. Without it Linux lets packets wait for up to a second.

When two supernodes do not reach each other, or only slowly, packets go over others by themselves: see [Ways over several supernodes](14_ways.md).

Measured with `iperf3` between containers on one machine: about 19 Gbit/s straight, and 2 to 9 Gbit/s over supernodes. The edge encrypts with two threads when there is much to do. A real line, and a smaller processor, give less. Try it: `make test-iperf`.

## Who can see what

| | The text | Which addresses talk | That something is sent, and how much |
|---|---|---|---|
| The two machines | yes | yes | yes |
| A supernode on the way | no | yes, it has to know where to send | yes |
| Who listens on the line to or between supernodes | no | no | yes, and the IP addresses of the machines |
| Who listens on your own network | no | yes | yes |

## What is not there

Messages between services, as `hmycelium` has them. Programs use the interface, with normal IPv6.
