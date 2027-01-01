# Who Is Where

**An edge signs "I am with supernode 2, number 17". Its supernode tells that directly to all others. The highest number wins. That is the whole protocol.**

With 1,000,000 edges on 4,000 supernodes, each has 250 edges on average.

## How a move goes

1. The edge connects to the new supernode, and keeps the old connection.
2. It signs the new place with a number that is one higher.
3. The new supernode sends the row to all others. What changes within 100 ms goes together.
4. The old supernode passes on what still comes, and answers the sender with the new row.
5. The edge lets the old one go after some seconds.

Nobody has to agree with anybody: each row has one owner, the edge. fly.io does this for the same reason: each server owns its own rows, so that they almost never conflict.

## Three ways to tell everybody

Calculated for supernodes in 20 cities, with one packet in a hundred lost:

| | Half know it | 99% | The last one |
|---|---|---|---|
| straight to each | 123 ms | 232 ms | 463 ms |
| over one in each city | 121 ms | 230 ms | 219 ms |
| gossip: each tells 6 others, 4 times | 457 ms | 611 ms | 703 ms |

"The last one" is the median over several runs, so it can be below the 99% of all runs together.

**Straight to each is the simplest and fast enough.** Sending one change to 4,000 others took 11 ms on one core, measured, and with 250 edges a supernode rarely has one to send. Over one in each city is a good second step, when the numbers grow.

## What it costs

A row with key and signature is 118 bytes. For each supernode:

| Moves of each edge in a day | Changes in a second | Traffic in, and the same out |
|---|---|---|
| 1 | 12 | 0.02 Mbit/s |
| 10 | 116 | 0.19 Mbit/s |
| 100, as with phones | 1,157 | 1.9 Mbit/s |
| 1,000 | 11,574 | 18 Mbit/s |

One core checks about 14,000 signatures in a second, measured with OpenSSL. So up to 100 moves a day takes less than a tenth of a core.

| All at once | Edges that move | To each supernode |
|---|---|---|
| one supernode stops | 250 | 0.03 MB |
| a city with 200 of them stops | 50,000 | 5.9 MB, half a second at 100 Mbit/s |
| one supernode starts with nothing | all | 118 MB, 9 seconds at 100 Mbit/s and about 70 seconds of one core |

A supernode keeps its table on disk, so that it starts with what it knew, and asks only for what is new.

## Is one still there

When all 4,000 greet each other each second, that is 4,000 packets and 3.5 Mbit/s, each way, all the time. Instead, 8 others watch each one. When most of them miss it, they tell everybody. The edges notice it themselves, and move.

## When it grows

Every supernode keeping everything works well to some 10 million edges: about 340 MB in the kernel. After that, three **keepers** for each edge, found by a calculation from its address, have its row, and the others ask one of them before the first packet. That costs 67 ms in half of the cases, once. Cloudflare went this way with 5 billion rows: it kept the whole copy on some servers only, as most rows were never used.

## What goes in Foundry

Only what changes seldom: **which supernodes there are**, with public address, key, region and state. Each supernode writes only its own record. Where an edge is never goes into Foundry: each move would be a commit, for ever.

Foundry needs the network, and the network needs the list. So each supernode keeps the last list on disk, and a few are built into the program.
