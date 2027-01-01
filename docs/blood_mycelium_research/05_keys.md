# Keys

**Only the two edges can open what they send each other. Supernodes never have a key for it, also not for a moment, so nothing that goes wrong in a supernode or in XDP can show it.**

The library `edge_seal` does it this way. What the old node does stands at the end.

## Who you are does not change

Each edge makes one secret, once, on its own machine, and it never leaves it. Two key pairs come from it: one to agree on keys with another edge (X25519), one to sign where the edge is (Ed25519). The address is a hash of both public halves.

So there is no service that says which key belongs to an address, and nobody who could lie about it:

1. A knows the address of B, from its contacts or whitelist.
2. A asks anybody for the public key of B, a supernode for example.
3. A makes the hash of what it got. Is it not the address of B, then the key is false, and A stops.

**This is what stops a man in the middle.** He would need another key with the same address. With the whole address that takes about 2^121 tries.

One thing stays outside of this: A must have the right address of B to begin with. Who gives A a false address, is who A talks to. So a name, a contact or an invitation has to be signed or checked by the people themselves.

## What you lock with is fresh each time

The fixed keys prove who it is. With them the two edges make a new key for each session, straight with each other: the handshake **Noise IK**, the one WireGuard uses. One packet there and one back, and again every two minutes.

| | Only the fixed key, for ever | Fixed key to prove, fresh key to lock |
|---|---|---|
| A supernode can read it | no | no |
| Somebody steals a secret key next year, and recorded everything | **reads all of it** | reads nothing of the past |
| A recorded packet is sent again | is accepted | is refused: each has a number |
| Much traffic with one key | AES-GCM with random numbers is advised for at most 2^32 packets: some 5 TB | never near it |

"Fresh" does not make it weaker or dependent on somebody: no third one takes part, and who does not have the fixed key cannot finish the handshake.

## What a supernode and XDP can do

XDP takes the cover off the head in front, and reads it: to whom, from whom. Then it puts on a new outer head and sends. The sealed part goes by as bytes.

| A bad supernode, or a fault in XDP | What happens |
|---|---|
| reads the content | impossible, it has no key |
| changes one bit of it | the receiver sees it and throws the packet away |
| changes sender or receiver in the head | the same: both addresses are part of the seal |
| gives a false public key | the hash is not the address; the edge stops |
| sends an old packet again | refused by its number |
| sends it to the wrong edge | that one cannot open it |
| **loses or delays packets** | **possible.** The edge notices, and takes another supernode |
| **sees who talks to whom, when, how much** | **possible.** Any network that forwards sees this |

## Each edge has its whole address to itself

The node of today gives each key a net: all addresses with the same first 64 bits, of which 57 come from the key. In the new network **one key is one address, and supernodes look up all of it**: 121 bits from the keys, in `600::/7`. The old network has `400::/7`, so a machine can be in both while we move. The weakness of [Two designs](02_two_designs.md) is then gone.

## A new supernode

**This is not made yet.** The list will come from the Blood ledger, which is worked on elsewhere; until then it is a file. What we need of it: there is no boss, and the supernodes agree.

1. The new one writes its request: key, public address, region, who runs it. It signs this.
2. The others test that it can be reached, and sign a yes.
3. With a yes of **two thirds** of the supernodes of that moment it is one.
4. **Everybody counts the signatures themselves.** So it does not matter who could write there.

Removing one goes the same way. The first three are written into the program.

- One person must not get two thirds by running many. So a request says who runs it, and each operator counts once.
- With thousands, two thirds is slow. Then a group that is chosen votes for the others. That rule can change later, with the same two thirds.

## How it is today

The node of today seals from edge to edge too, and takes the address from the key. But it has the left column of the table above: one key for ever between two nodes, and no numbers against repeating. That was the protocol of the old network, which we no longer have to follow.

## Before we trust it

It is Noise as it is written, and it gives the bytes of two published sets of test vectors. Tests attack it with changed, repeated and old messages, and a false sender, and all fail. **Nobody from outside has looked at it yet. That has to happen before it carries what matters.**
