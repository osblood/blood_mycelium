# Start

**Two commands make a machine part of the network: one to install, one to look.** It needs Linux, OpenSSL 3, and to build it Blood 0.0.28. On macOS it was not tried yet.

```bash
cd ~/hero/code/blood_mycelium
make run            # builds, installs ~/hero/bin/hmycelium, starts it under hero_proc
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

The first start makes a secret key and links to the public nodes, which ThreeFold runs. Other nodes on the same local network are found by themselves.

Give your key or address to somebody, and they can reach you:

```bash
hmycelium ping 5d2:adbb:5838:cdc2:c91c:cce4:3cb8:6f88
```

`ping` needs a node of blood_mycelium at the other side. A Rust node answers `ping6` over the interface.

## Link to a node you know

```bash
hmycelium link tcp://192.0.2.7:9651
hmycelium peers
hmycelium unlink tcp://192.0.2.7:9651
```

`quic://192.0.2.7:9651` makes the same link over QUIC, which goes over UDP. **Take QUIC when the line loses packets**: a packet that is lost does not hold up those after it.

One link is enough to reach everybody. Links that stay are not touched when you add or remove another.

## Settings

`hmycelium settings` shows them, `hmycelium set NAME VALUE` changes one, now and for each start.

| Name | Value | At first |
|---|---|---|
| `on` | `on` or `off` | `on` |
| `port` | the port for links, the same number for TCP and for QUIC (UDP); `0`: the node takes a free one | `0` |
| `discovery` | find nodes on the local network | `on` |
| `interface` | name of the interface; `-`: none | none |
| `net` | what goes over the interface; `-`: only your own `/64` | `400::/7` |
| `topics` | topics of messages that are always open, with commas between | none |

**Give a fixed port when others have to link to you**, and open it in your firewall, for TCP and UDP: `hmycelium set port 9651`. A change of `port` or `discovery` takes all links down for a moment. The other settings do not.

## Files

They are in `~/hero/var/blood_mycelium/`, and only you can read the key.

| File | Holds |
|---|---|
| `secret.key` | the secret key. **Who has it, is this machine.** Keep a copy when others know your address |
| `settings.json` | the settings |

Do you come from the Rust program? Stop it, and copy its `priv_key.bin` to `secret.key` before the first start: the machine keeps its address. Never let two nodes run with one key.

## Commands

| Command | Does |
|---|---|
| `status` | who this node is. Ends with 1 when something is wrong, and says what |
| `peers`, `routes`, `traffic` | links; ways; what was sent |
| `owner ADDRESS` | the key that belongs to an address |
| `ping NODE [BYTES]` | a message there and back |
| `send`, `receive`, `reply` | see [Messages](04_messages.md) |
| `interface make`, `interface remove` | for root, see [The Interface](03_interface.md) |
| `--start` `--stop` `--restart` `--status` `--logs` `--health` | as in every Hero program |

`NODE` is a key or an address. The commands work without hero_router: the program sees that you own the key.
