# The Interface

**With an interface every program on the machine can use the network, without knowing of it.** It works on Linux. The kernel lets only root make one, so there are two ways.

## The node runs as root

```bash
hmycelium set interface myc0
ping6 5d2:adbb:5838:cdc2:c91c:cce4:3cb8:6f88
```

The node makes the interface, gives it the address, and sends `400::/7` over it. It goes when the node stops.

## The node runs as a user

Root makes the interface once, for that user. Then the node needs no rights.

```bash
hmycelium set interface myc0         # says that only root may make it
sudo ~/hero/bin/hmycelium interface make myc0 $USER $(hmycelium status | awk '$1=="address"{print $2}')
hmycelium status                     # within three seconds: myc0 is up
ip -6 addr show myc0                 # verify the assigned 400::/7 address
```

It stays until the machine starts again, or until `sudo hmycelium interface remove myc0`. To have it after each start, let a systemd unit of root run the `interface make` line.

## Two nodes on one machine

Only one interface can have `400::/7`. When there is one already, such as that of the Rust program, the node leaves it alone, takes only its own `/64`, and says so in `status`. For root's `interface make`, put `-` at the end for the same.

## Your firewall

**Everybody in the network can reach what listens on your machine**, also behind a router that kept strangers out until now. A service that listens on `::` listens here too. Decide what may come in:

```bash
sudo nft add table inet myc
sudo nft add chain inet myc in '{ type filter hook input priority 0; }'
sudo nft add rule inet myc in iifname myc0 ct state established,related accept
sudo nft add rule inet myc in iifname myc0 meta l4proto ipv6-icmp accept
sudo nft add rule inet myc in iifname myc0 tcp dport 22 accept
sudo nft add rule inet myc in iifname myc0 drop
```

The sender address of a packet can be trusted: the node drops each one whose address does not belong to the key that sealed it. So a rule may name addresses.

## What programs notice

- Packets are at most 1400 bytes (TCP negotiates MSS automatically); `traceroute` shows overlay hops.
- Unreachable destinations return a standard error after 15 seconds while the node queries the mesh.
- Your entire `/64` routes to this machine, so containers can use addresses inside it when IPv6 forwarding is enabled.
