# A supernode

**A supernode passes packets on for others, and can read none of them.** It needs a machine that everybody can reach, with port 9660 open, for UDP and for TCP. Edges come over TCP when their network lets no UDP out; supernodes only use UDP between each other.

```bash
make supernode-run                  # build, install, start
hmycelium_supernode status          # its key, and how many machines and supernodes it has
hmycelium_supernode supernodes      # how far each other one is, and over whom it is reached
hmycelium_supernode find 600:...    # with which supernode a machine is
hmycelium_supernode traffic         # what was passed on, and what was thrown away
```

It has no interface and no address for apps. When people have to reach apps on this machine too, run `hmycelium_edge` beside it.

## How many do you need

- **One is enough** to begin with. When it stops, only machines on the same network still reach each other.
- **With two, one may stop.** Each edge always keeps a link with two.
- **Put them where your people are.** A packet goes over the supernode closest to each side, so two that are close make a short way.

## The list

Each supernode is one line: number, key, where it is, area. What comes after `#` is for people.

```text
1 9f3c...  203.0.113.7:9660    europe   # in the cellar
2 51ab...  [2001:db8::7]:9660  asia
```

**To add one:** put its line in the file, and give the file to all supernodes and then to all edges.

```bash
hmycelium_supernode supernodes supernodes.txt
hmycelium_edge supernodes supernodes.txt
```

It counts at once, and no link that stays in the list is broken. A supernode that is not on the list does nothing, and says so in its `status`. Never give a number to another machine while the old one still runs.

**To take one away:** stop it first, so that its edges go to another one without silence. Then give all the shorter list.

## Settings

| Setting | At first | What it does |
|---|---|---|
| `on` | on | off: it passes nothing on |
| `port` | 9660 | the port, for UDP and TCP. It has to be the one in the list |
| `fast` | none | the network cards on which the kernel of Linux passes packets on. `-` is none |

Two supernodes on one machine need two ports, such as 9660 and 9662. Not 9661: edges use that one to find each other.

## Let the kernel do the work

```bash
sudo hmycelium_supernode set fast eth0
```

Linux can pass packets on before they reach any app. This is called XDP. It needs a supernode that runs as root, and a network card that can do it. Most cards of servers can. `status` says for each card whether it works. What the kernel cannot do, the app does, so nothing is lost when it does not work.

Try it first on a machine that you can also reach in another way, as this is the card that you come in by.

**In a container** run `sudo hmycelium_supernode cable NAME` on the machine too, for the other end of its virtual cable. Without it Linux lets packets wait for up to a second.

## Its key

It is in `~/hero/var/mycelium_supernode/secret.key`. All others know this supernode by it. With a new key it is another supernode, and everybody needs a new list.
