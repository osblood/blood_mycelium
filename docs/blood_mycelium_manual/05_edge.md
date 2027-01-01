# Your machine: the edge

**`hmycelium_edge` puts one machine in the network.** You give it the list of supernodes once. After that there is nothing to do.

```bash
hmycelium_edge status               # who this machine is, and whether all is well
hmycelium_edge supernodes           # how far each supernode is
hmycelium_edge neighbours           # other edges on the same network
hmycelium_edge peers                # with whom this machine talks, and over which way
hmycelium_edge ping 600:...         # there and back
hmycelium_edge traffic              # what was sent, came, and was refused
```

`status` ends with exit code 1 when something is wrong, so a script can use it.

## Settings

`hmycelium_edge settings` shows them. `hmycelium_edge set NAME VALUE` changes one, at once and for ever.

<!-- mdbooklet:avoid-break-start -->
| Setting | At first | What it does |
|---|---|---|
| `on` | on | off: this machine is not in the network, and the app keeps running |
| `interface` | none | the name of the network interface, such as `sn0`. `-` takes it away |
| `allow_all` | on | off: only who is on your list may talk with this machine |
| `discovery` | on | find other edges on the same network. It uses UDP port 9661 |
| `tcp` | auto | `auto`: UDP, and TCP when no supernode answers over UDP. `always` or `never` when you want it otherwise |
| `port` | 0 | the UDP port of the edge. 0: it takes a free one |
<!-- mdbooklet:avoid-break-end -->

## When UDP does not get through

Some networks, as in hotels and offices, let no UDP out. **The edge sees that after some seconds, and goes to its supernodes over TCP.** It asks now and then whether UDP works again, at least each minute at first, and goes back by itself. In `status` it says `over TCP` behind the supernode.

It works as well, and is as safe: the packets are the same, sealed for the other edge. On a line that loses packets it is slower, as TCP holds up all that comes after a lost one. With a new list of supernodes an edge over TCP is silent for a moment. And a network that only lets web pages through, on ports 80 and 443, stops it too.

## Who may come in

**At first everybody in the network can try to reach this machine**, also when it is behind a router that kept strangers out until now. Make a list of who may:

```bash
hmycelium_edge allow 600:...        # first the list
hmycelium_edge set allow_all off    # then only these. An empty list lets nobody in
hmycelium_edge refuse 600:...       # out again, at once
```

It counts both ways: this machine cannot reach the others either. A list of addresses is enough, as nobody can use the address of another one.

To open only some ports, use the firewall of Linux for the interface. Here only `ssh` may come in:

```bash
sudo nft add table inet sn
sudo nft add chain inet sn in '{ type filter hook input priority 0; }'
sudo nft add rule inet sn in iifname sn0 ct state established,related accept
sudo nft add rule inet sn in iifname sn0 meta l4proto ipv6-icmp accept
sudo nft add rule inet sn in iifname sn0 tcp dport 22 accept
sudo nft add rule inet sn in iifname sn0 drop
```

## The interface

**With it, every app on the machine can use the network, and knows nothing of it.** It works on Linux. Only root may make one, so there are two ways.

- **The edge runs as root:** `hmycelium_edge set interface sn0`. It goes when the edge stops.
- **The edge runs as you:** root makes it once, and it stays until the machine starts again.

```bash
hmycelium_edge set interface sn0
sudo ~/hero/bin/hmycelium_edge interface make sn0 $USER $(hmycelium_edge status | awk '$1=="address"{print $2}')
hmycelium_edge status                # within some seconds: sn0 is up
```

`sudo hmycelium_edge interface remove sn0` takes it away.

## Two users on one machine

Each user can have an edge, with an address of its own. **Only one of them gets a network interface:** two would both claim the way to `600::/7`. The other edge can send a ping with `hmycelium_edge ping`, but does not answer one, as nothing stands behind it.

## The key

It is in `~/hero/var/mycelium_edge/secret.key`, and only you can read it. **Who has this file, has your address.** Keep a copy in a safe place when others rely on the address. To move the address to a new machine, stop the edge here, and put the file there before its first start. Never run two edges with the same key.
