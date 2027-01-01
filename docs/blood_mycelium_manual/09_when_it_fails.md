# When it fails

**Begin with `status`. It says in plain words what is wrong.**

```bash
hmycelium_edge --status       # does the app run?
hmycelium_edge status         # is all well, and if not, why?
hmycelium_edge supernodes     # does any supernode answer?
hmycelium_edge --logs         # what it said
```

`hmycelium_supernode` has the same commands.

## The edge

<!-- mdbooklet:avoid-break-start -->
| What you see | What to do |
|---|---|
| `supernode   none` | Does `hmycelium_edge supernodes` show one that answers? If not: is port 9660 open at the supernode, and does your network let UDP or TCP out to it? |
| `no supernode has it yet` | wait some seconds after a start. Does it stay, then the supernode is not on its own list |
| `the clock of this machine is wrong: no supernode takes it` | set the clock of this machine. An edge signs with the time, and may be at most ten minutes ahead |
| `only root may make the interface` | let root make it: see [The interface](05_edge.md) |
| `the interface sn0 is in use` | another app has it. Take another name |
| `interface   none` | apps cannot use the network yet: `hmycelium_edge set interface sn0` |
| `no answer came in time` | is the other machine on? Does it have an interface? One without does not answer a ping. Does one of the two have `allow_all` off? |
| `nobody on the own network can be heard: port 9661 is taken` | another edge or app on this machine has it. The edge works, and only does not find others on the same network |
| a ping works, an app does not | does that app listen on IPv6? Does a firewall stop it? |
| two machines in one house go over a supernode | their network keeps them apart, as in many guest networks. It works, only slower |
<!-- mdbooklet:avoid-break-end -->

## The supernode

<!-- mdbooklet:avoid-break-start -->
| What you see | What to do |
|---|---|
| `this supernode is not on the list, so it does nothing` | add its key to the list, and give the list to all |
| `nobody can come over TCP: port 9660 is taken` | another app has that TCP port. Edges still come over UDP |
| `no other supernode answers` | is UDP 9660 open on both? Do both have the same list? |
| `port 9660 is taken` | another app, or another user's supernode, has it. Take another port, and write that in the list |
| `over others 4 as the straight way is broken` | nothing to do. It found another way: see [Ways over several supernodes](04_ways.md) |
| `traffic` shows `too far` going up all the time | tell us: it should stay close to 0 |
| with `fast` in a container, everything waits | run `hmycelium_supernode cable NAME` on the machine: see [A supernode](06_supernode.md) |
<!-- mdbooklet:avoid-break-end -->

## When it is slow

1. `hmycelium_edge supernodes`: how far is the first one? Packets cannot be faster than the way to it.
2. `hmycelium_edge peers`: do they go straight, or over a supernode?
3. Is one processor core busy all the time? Then that is the limit: see [How fast it is](08_measured.md).
