# hmycelium: start

**In five minutes you can install `hmycelium`, start your encrypted overlay node, inspect your IPv6 address and peers, and ping another node.** Building requires Linux or macOS, OpenSSL 3 (on a Mac: `brew install openssl@3`), and Blood 0.0.29.

## Step 1: Build, install, and start the overlay

Build `hmycelium`, install it to `~/hero/bin/hmycelium`, and start the daemon under `hero_proc`:

```bash
cd ~/hero/code/blood_mycelium
make run            # builds, installs ~/hero/bin/hmycelium, starts it under hero_proc
hmycelium --health  # confirms the daemon responds
```

On first start, the node generates its secret key in `~/hero/var/blood_mycelium/secret.key`, connects automatically to the public ThreeFold bootstrap peers, and enables local network discovery so nearby nodes link directly.

If the daemon was stopped earlier, start or restart it anytime with:

```bash
hmycelium --start
hmycelium --logs    # inspect live startup and peer log output
```

## Step 2: Inspect your IPv6 address and node key

Run `hmycelium status` to view your identity, listening port, active peer count, and reachable nodes:

```bash
hmycelium status
```

```text
key        d144c3f360d0303021d8c95523feafca21ce6c8f55ebe285f86c29328a819831
address    5d2:adbb:5838:cdc2:c91c:cce4:3cb8:6f88
own net    5d2:adbb:5838:cdc2::/64
port       41873
links      3
nodes      12
```

- **`key`** is your 64-hex public identity.
- **`address`** is your IPv6 address inside `400::/7`. Share either `key` or `address` with another user so they can reach you.
- **`own net`** is your `/64` prefix — every address inside it routes to this machine.
- **`links`** and **`nodes`** confirm how many direct peers are up and how many total nodes are reachable across the mesh.

## Step 3: Inspect peers and routes

Check which neighbours are connected, their measured round-trip cost, and traffic counters:

```bash
hmycelium peers     # direct neighbours: state, kind, endpoint, RTT cost, bytes
hmycelium routes    # routing table (* marks the chosen route per /64)
```

To add or remove a specific peer manually over TCP or QUIC:

```bash
hmycelium link tcp://192.0.2.7:9651
hmycelium link quic://192.0.2.7:9651
hmycelium unlink tcp://192.0.2.7:9651
```

**Prefer `quic://` on lossy or high-latency links:** because QUIC runs over UDP with independent framing, one lost packet does not stall subsequent packets. One working peer is enough to reach the entire overlay; adding or removing a peer does not interrupt existing links.

## Step 4: Ping across nodes

Test end-to-end encrypted reachability to another `blood_mycelium` node by key or IPv6 address (default payload is 64 bytes; optionally pass a size up to 16 MiB):

```bash
hmycelium ping 5d2:adbb:5838:cdc2:c91c:cce4:3cb8:6f88
hmycelium ping 5d2:adbb:5838:cdc2:c91c:cce4:3cb8:6f88 4096
```

```text
64 bytes there and back in 14.320 ms
```

To resolve an IPv6 overlay address back to its 64-hex public key:

```bash
hmycelium owner 5d2:adbb:5838:cdc2:c91c:cce4:3cb8:6f88
```

`hmycelium ping` uses the native messaging layer and works with any `blood_mycelium` peer without a TUN interface. To ping a Rust Mycelium node, attach the Linux TUN interface (see [The Interface](13_first_interface.md)) and use standard `ping6`.

## Step 5: Quick troubleshooting check

If `links` stays at `0` or a ping times out:

1. Check `hmycelium status` — it exits with code `1` and prints a plain-language reason whenever something is wrong.
2. Run `hmycelium peers` — if every peer shows `trying`, verify outbound firewall rules or link a reachable peer.
3. Run `hmycelium traffic` and `hmycelium --logs` to inspect dropped packets, unanswered messages, and daemon errors.

For specific error messages and recovery steps, see [When It Fails](18_first_when_it_fails.md).

## Settings

`hmycelium settings` prints the current configuration; `hmycelium set NAME VALUE` updates a setting immediately and persists it across restarts.

<!-- mdbooklet:avoid-break-start -->
| Name | Accepted values | Default |
|---|---|---|
| `on` | `on` or `off` | `on` |
| `port` | Listening port for both TCP and QUIC (UDP); `0` lets the OS pick a free port | `0` |
| `discovery` | `on` or `off` — automatic peer discovery on the local LAN | `on` |
| `interface` | Linux TUN interface name (e.g. `myc0`); `-` disables the interface | none |
| `net` | CIDR routed over the TUN interface; `-` routes only your own `/64` | `400::/7` |
| `topics` | Comma-separated message topics kept permanently open; `-` clears them | none |
<!-- mdbooklet:avoid-break-end -->

**Set a fixed port when other nodes need to dial you** and open that port in your firewall for both TCP and UDP:

```bash
hmycelium set port 9651
```

Changing `port` or `discovery` briefly bounces links; all other settings apply without dropping connections.

## Files and key migration

State is stored under `~/hero/var/blood_mycelium/`. The secret key is owner-readable only (`0600`).

<!-- mdbooklet:avoid-break-start -->
| File | Contents |
|---|---|
| `secret.key` | The 32-byte X25519 secret key. **Whoever holds it owns this node's IPv6 address.** Back it up once others rely on your address |
| `settings.json` | Persisted node settings and configured peers |
<!-- mdbooklet:avoid-break-end -->

Migrating from the Rust Mycelium node? Stop the Rust daemon and copy its `priv_key.bin` to `~/hero/var/blood_mycelium/secret.key` before the first start so the machine keeps its exact IPv6 address. Never run two nodes simultaneously with the same key.

## Command reference

<!-- mdbooklet:avoid-break-start -->
| Command | Purpose |
|---|---|
| `status` | Show identity, links, nodes, and interface status (exits `1` on any fault) |
| `peers` | List direct neighbours, link states, RTT costs, and byte counters |
| `link ENDPOINT` / `unlink ENDPOINT` | Add or remove a persistent `tcp://` or `quic://` peer |
| `routes` | Show known overlay routes (`*` = active) and pending lookups (`?`) |
| `traffic` | Show packet, interface, and message counters plus busiest peers |
| `settings` / `set NAME VALUE` | Inspect or update persistent node settings |
| `owner ADDRESS` | Resolve an overlay IPv6 address to its 64-hex public key |
| `ping NODE [BYTES]` | Measure round-trip latency to a `blood_mycelium` node |
| `send` / `receive` / `reply` | Exchange encrypted topic messages: see [Messages](14_first_messages.md) |
| `interface make` / `interface remove` | Create or remove a user-owned TUN device as root: see [The Interface](13_first_interface.md) |
| `--start` `--stop` `--restart` `--status` `--logs` `--health` | Standard Hero service lifecycle flags |
<!-- mdbooklet:avoid-break-end -->

`NODE` accepts either a 64-hex key or an IPv6 address. CLI commands authenticate directly using `secret.key` and work even when `hero_router` is not running.
