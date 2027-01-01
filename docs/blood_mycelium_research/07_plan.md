# Plan

**The network works on one machine. Next come the ledger, two real machines, and somebody from outside who looks at the seal.**

| Step | State |
|---|---|
| 1. Seal between edges: Noise IK, one key is one address | made and tested |
| 2. Finding each other on a local network | made; three edges do, also without internet |
| 3. Table, signed rows, who tells whom | made; tested with 4,000 links, and a million homes in the kernel |
| 4. Relay in the kernel (XDP), and the same in the app | made; both decide the same |
| 5. The two apps, as Hero services with methods and a command line | made, and installed on one machine. See [What is built](08_built.md) |
| A simulator: 20 supernodes, 100 edges, five regions, NAT | made: [Simulated](09_simulated.md) |
| Ways over three and four supernodes, when the straight one is broken or slow | made: [What is built](08_built.md) |
| iperf3 over the interface, in containers | made: [iperf3](10_iperf.md) |
| 6. The list of supernodes from the Blood ledger, with votes | **waits for the ledger**; a file until then |
| 7. XDP between two real machines | to do: it needs a second machine |
| 8. Somebody from outside looks at the seal | to do, before it carries what matters |
| 9. Messages between services | to do, before it can take the place of `hmycelium` |

## Decided on 1 January 2027

- It is our own network. It does not work together with the old one, and we install it on our own machines.
- Supernodes agree together on a new supernode. The Blood ledger will hold their list and the votes.
- Sealed at the source, opened at the destination, and XDP between the supernodes.
- The lines do not show which addresses talk. It was measured first, and then built.

## To decide

- Which second machine is there for the test between two real ones?
- How large a share of the votes does a new supernode need? Advice: two thirds.
- Who writes the ledger first, and is its DNS the source of names?

## Run it again

```bash
research/supernode/lab.sh 3 net     # the whole path, 60 seconds, needs sudo
research/supernode/lab.sh 2 time    # the time for one packet
python3 research/supernode/spread.py  # the model of 4,000 supernodes
target/research/lab table           # the table of an ordinary program
target/research/lab fanout 4000 100 # one change to 4,000 others
```

It was measured on 1 January 2027 on an AMD Ryzen 7 7700 with Linux 6.8, with other work on the machine. The lab makes four network namespaces, and removes them. It touches nothing else.
