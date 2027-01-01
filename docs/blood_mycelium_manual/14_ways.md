# Ways over several supernodes

**When all is well a packet passes two supernodes. When the straight way between those two is broken, or slow, it goes over one or two others.** So there are never more than four. Nobody has to set this up, and there is nothing to switch on.

<!-- mdbooklet:image width="92%" align="center" caption="Two supernodes when all is well, and up to four when that is the only way, or the faster one" -->
![Ways](svg/03_ways.svg)

## When a way is broken

It happens that a part of the internet does not reach another part, while both reach the rest. A supernode sees that in 1.5 to 2.5 seconds: the other one is silent, and does not answer when asked.

1. It asks eight others, at random: *do you reach these?*
2. Who does, says how far it is. Who only knows a way over somebody else, says over whom, and that one is asked next.
3. The best answer is used at once, and asked again each second.
4. When the straight way is good again for three seconds, packets go straight again. That costs no packet.

What the two supernodes have to tell each other, such as where edges are, takes the same way. It stays sealed between the two: who carries it cannot read or change it.

## When a way is slow

The internet does not always take the shortest way. From 1 to 4 may take 400 ms, while 1 to 2, 2 to 3 and 3 to 4 take 170 ms together. Then packets go over 2 and 3.

- **Each supernode measures how far each other one is**, with every beat.
- **Each second it asks one other, at random, how far up to 150 others are from there.** So it finds faster ways over time, in some seconds with twenty supernodes, and in minutes with thousands.
- **Another way is only taken when it is clearly faster:** by a fifth, and more than 5 ms. Else packets would go to and fro between two that are as good.
- **Is it not faster any more, packets go straight again.**

## Look at it

```bash
hmycelium_supernode status
```

```text
supernodes  19 of 19 others answer
over others 4 as the straight way is broken, 2 as that is faster
```

```bash
hmycelium_supernode supernodes
```

```text
1  answers  knows our machines  90 ms                                      203.0.113.7:9660   america
2  answers  knows our machines  341 ms over 1, 3 steps (straight 800 ms)   198.51.100.2:9660  asia
3  answers  knows our machines  210 ms over 1, 2 steps (straight is broken) 192.0.2.9:9660    brazil
```

Times are there and back. A step is a link between two supernodes: three steps are four supernodes. Programs get the same as `over`, `steps`, `ms` and `straight_ms` from the method `supernode_list`.

## Why nothing goes in circles

- Each packet counts down, and the fifth supernode throws it away. `traffic` shows these as `too far`; it should stay close to 0. A few can come when an edge moves to another supernode while packets to it are on a way over four: the old one sends them on, and that is one too many. TCP sends them again.
- A supernode that passes on for another one takes a detour itself only when enough steps are left, and never back to where the packet came from.
- It offers a way only when that is short enough to be used.

## What it costs

| | |
|---|---|
| While all is well | one question each second, and one beat each second for each other supernode, at most 2,000 a second |
| For each packet that goes over others | one lookup more in the kernel, and the work of each supernode on the way |
| When a supernode is gone for good | it is asked for less and less, at last each 30 seconds |

Nobody tells all others what is broken or slow. That is what keeps it small: with 4,000 supernodes, one that stops would else make 16 million messages.

## What it cannot do

- **More than four supernodes in a row.** Edges that can only reach each other over five do not reach each other.
- **An edge that reaches only one supernode, and that one reaches no other.** An edge chooses by how far a supernode is, and does not see that it stands alone.
- **See that a supernode throws packets away on purpose.** It can make a way look fast and then drop what comes. It cannot read or change anything. Supernodes are on the list because they are trusted to pass packets on.
