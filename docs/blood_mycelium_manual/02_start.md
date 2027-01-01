# Start

**Put an edge on each machine. It knows our supernodes, so it works at once.** You only need supernodes of your own when you want a network of your own.

It runs on Linux. To build it you need Blood 0.0.29 and OpenSSL 3.

## With our supernodes

On each machine that has to be in the network:

```bash
cd ~/hero/code/blood_mycelium
make edge-run                        # builds, installs and starts it
hmycelium_edge set interface sn0     # as root. Not root? See below
hmycelium_edge status
```

That is all. `status` shows the address of this machine, and the supernode it uses. Go on with [Use it](#use-it).

When your network lets no UDP out, the edge goes over TCP by itself, within about eight seconds. `status` then says `over TCP`.

## With supernodes of your own

### 1. The supernode

On a machine with a public address, such as a server that you rent:

```bash
cd ~/hero/code/blood_mycelium
make supernode-run              # builds, installs and starts it
hmycelium_supernode status      # shows its key
```

Open port 9660 to everybody in the firewall of that machine, for UDP and for TCP.

### 2. The list

Make a file with one line for each supernode: a number, its key, where it is, and a word for the area. Call it `supernodes.txt`.

```text
1 9f3c...  203.0.113.7:9660    europe
2 51ab...  [2001:db8::7]:9660  asia
```

Give it to each supernode:

```bash
hmycelium_supernode supernodes supernodes.txt
```

**The list says whom to trust.** So bring it to your other machines in a way that you trust, such as `scp`.

### 3. The edges

On each machine that has to be in the network:

```bash
make edge-run
hmycelium_edge supernodes supernodes.txt
hmycelium_edge set interface sn0     # as root. Not root? See below
hmycelium_edge status
```

```text
key         1bad...
address     600:a1b2:77d7:7d6b:2345:c91:2dd8:a4ee
port        60883
supernode   1, 9.812 ms
ready       2
neighbours  0
interface   sn0 is up
```

Only root may make an interface. How to do it for an edge that runs as you: [The interface](05_edge.md).

| Line | What it says |
|---|---|
| `address` | give this to who wants to reach this machine |
| `supernode` | the one it uses now, and how far that is, there and back |
| `ready` | with how many supernodes it has a link. Two is best: the second one stands ready |
| `neighbours` | how many other edges are on the same network |

## Use it

```bash
hmycelium_edge ping 600:c3d4:...     # the network itself, without the interface
ping 600:c3d4:...                    # the same with an app of Linux
ssh you@600:c3d4:...
```

In a browser an address stands between brackets: `http://[600:c3d4:...]:8080/`.

Everybody in the network can now try to reach this machine. Decide who may: see [Who may come in](05_edge.md).

## Another machine later

The same again. The supernodes need no change for a new edge.
