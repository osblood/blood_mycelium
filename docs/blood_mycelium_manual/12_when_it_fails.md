# When It Fails

**`hmycelium status` tells you what is wrong in plain words and exits with code `1` on any fault. Start there.** Full daemon logs are always available at `hmycelium --logs`.

## Five-step triage checklist

Run these commands in order whenever a link, route, or message misbehaves:

```bash
hmycelium --status   # 1. Is the daemon running under hero_proc?
hmycelium status     # 2. Identity, peer/node counts, interface status, and fault text
hmycelium peers      # 3. Are neighbours "up", "trying", or "down"?
hmycelium traffic    # 4. Check retransmits, dropped packets, and refused/lost messages
hmycelium --logs     # 5. Inspect daemon startup and runtime logs
```

## Common errors and fixes

<!-- mdbooklet:avoid-break-start -->
| Message or symptom | What to do |
|---|---|
| `no link is up yet` | Wait ten seconds, then run `hmycelium peers`. If every peer is `trying`, check outbound network access and firewall rules, or add a reachable peer with `hmycelium link quic://<host>:9651` |
| `nobody can link to this node: its port is taken` | Another process holds the configured port: run `hmycelium set port 0` (or pick a free port) |
| `this program may not make the interface: only root may` | Let root create the user-owned TUN interface once: see [The Interface](03_interface.md) |
| `the interface is there, but it is off or does not have the address` | Root created the interface for a different address: remove it (`sudo hmycelium interface remove myc0`) and recreate it with the address from `hmycelium status` |
| `400::/7 goes over … already` | Another Mycelium node already routes `400::/7`. Fine when intentional; otherwise stop the other node |
| `no answer came in time` | Verify the remote node is online with `hmycelium owner ADDRESS`. Note that Rust Mycelium nodes do not answer `hmycelium ping` — use `ping6` over the TUN interface instead |
| `settings.json: …` | Hand-edited configuration is invalid. The node refuses to start so nothing is overwritten: fix the JSON in `~/hero/var/blood_mycelium/settings.json` |
| CLI does not answer | The daemon is stopped: start it with `hmycelium --start` and check `hmycelium --logs` |
<!-- mdbooklet:avoid-break-end -->

## Tests

`test-pair` runs in isolated network namespaces, leaving any running node and TUN interface untouched:

<!-- mdbooklet:avoid-break-start -->
| Command | What it verifies |
|---|---|
| `make test` | Protocol, routing, sealing, and messaging rules with in-memory nodes |
| `make release test-pair` | Root and non-root services: links, TUN, ICMP, multi-hop relay, messages, Rust interop (`sudo`, ~1 min) |
| `make performance` | Throughput and latency side by side with the Rust node: see [Measured](09_measured.md) |
<!-- mdbooklet:avoid-break-end -->
