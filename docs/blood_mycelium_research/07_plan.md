# Plan

**First the real network card, as that is the largest thing we do not know. Then the library, then the two programs.**

| Step | Done when |
|---|---|
| 1. New seal: Noise IK between edges, one key is one address | the vectors of Noise pass, and a lying supernode gets nowhere |
| 2. Finding each other on a local network | three nodes do, also without internet, and when one comes back |
| 3. XDP between two real machines | we know packets each second and delay over a real card |
| 4. Library `supernode_table`: rows, signatures, who wins | a million edges and 4,000 supernodes in one test, with moves, losses and stops |
| 5. Library `supernode_relay`: XDP, and the ordinary program beside it | both pass the same tests; a move loses no packet |
| 6. `hmycelium_supernode`, and `hmycelium` that chooses one and has a second ready | a supernode is killed, and edges go on within three seconds |
| 7. The list of supernodes in Foundry, with votes | a new one is in after two thirds said yes, and not before |

## Decided on 1 January 2027

- It is our own network. It does not work together with the old one, and we install it on our own machines.
- Supernodes agree together on a new supernode.
- Sealed at the source, opened at the destination, and XDP between the supernodes.

## To decide

**May the line between supernodes show which addresses talk?** It makes XDP simple. Advice: hide them, and measure first what that costs.

## Run it again

```bash
research/supernode/lab.sh 3 net     # the whole path, 60 seconds, needs sudo
research/supernode/lab.sh 2 time    # the time for one packet
python3 research/supernode/spread.py  # the model of 4,000 supernodes
target/research/lab table           # the table of an ordinary program
target/research/lab fanout 4000 100 # one change to 4,000 others
```

It was measured on 1 January 2027 on an AMD Ryzen 7 7700 with Linux 6.8, with other work on the machine. The lab makes four network namespaces, and removes them. It touches nothing else.
