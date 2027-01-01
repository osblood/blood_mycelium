# How it works

**Your machine seals each packet for the machine it is for. Supernodes only bring it there.** This page follows one packet, and then shows how edges and supernodes find each other.

## The way of a packet

<!-- mdbooklet:image width="100%" align="center" caption="From an app on machine A to an app on machine B" -->
![The way of a packet](svg/02_path.svg)

1. Your app sends to an address that begins with 6 or 7, such as `6c4:a1b2:...`. Linux gives that to the interface, and so to the edge.
2. The edge cuts it into packets of at most 1,360 bytes, and seals each one for B.
3. Is B on the same network, then it goes straight. Else it goes to the supernode.
4. The supernode looks where B is. Is B with another supernode, then it goes there first.
5. Edge B opens it, and looks whether it really came from A. Then the app gets it.

**So there are at most two supernodes on the way when all is well.** When a part of the internet is broken or slow there can be up to four: see [Ways over several supernodes](04_ways.md).

Normally all of this goes over UDP. When a network lets no UDP out, the edge takes TCP to its supernode, with the same sealed packets in it.

## Edge or supernode

| | Edge | Supernode |
|---|---|---|
| Where | on each machine | on a few, with a public address |
| Has an address in the network | yes | no: run an edge beside it when you need that |
| Interface for apps | yes | no |
| Can open what is sent | only what is for itself | nothing |
| Knows where all others are | no, only its supernodes | yes, of every edge |
| How many | a million is the plan | some thousands is the plan |

## An address comes from keys

<!-- mdbooklet:image width="92%" align="center" caption="Nobody gives out addresses. Each edge makes its own, and no two are the same" -->
![Address](svg/07_address.svg)

At its first start an edge makes a secret. The address follows from it. So:

- **The address never changes**, also when the machine moves to another house or country.
- **Nobody can take it over.** For that he would need other keys with the same address. To find those is not possible with any computer that we know of.
- **Lose the secret, and the address is gone.**

## How two edges meet

A wants to send to B for the first time, and only knows its address.

<!-- mdbooklet:image width="100%" align="center" caption="The first packet waits for this. After that there is nothing to wait for" -->
![First contact](svg/04_first_contact.svg)

- **Step 2 can be answered by anybody, also by a liar.** That does no harm: wrong keys give another address, and A stops.
- **Steps 3 and 4 make a secret that is new each time.** It is never sent. Who steals the key of a machine later, cannot open what was recorded before.
- **Each packet has a number.** One that comes twice is thrown away.

It is the same handshake as WireGuard uses (Noise IK), with the same kinds of keys.

## Where everybody is

<!-- mdbooklet:image width="100%" align="center" caption="How an edge chooses its supernode, and how the others come to know it" -->
![Place](svg/05_place.svg)

**Each supernode knows of every edge where it is.** So it has to ask nobody when a packet comes. Nobody has to agree about it either: each edge says it for itself, and signs it.

An edge keeps measuring. When another supernode is much closer, it moves there, and no packet is lost.

## What a supernode does

<!-- mdbooklet:image width="100%" align="center" caption="The same five steps, in the app or in the kernel of Linux" -->
![Supernode](svg/08_supernode.svg)

**The cover hides the addresses on the line.** Each line has a key of its own: from the edge to its supernode, between two supernodes, and from the last supernode to the other edge. The seal underneath stays closed all the way.

## On your own network

Edges call each other when they start, and then every half a minute. Who hears it, answers. After that they talk straight, without a supernode, and also without internet.

When one of them goes to another place, packets go over the supernodes again after five seconds. Nobody has to do anything.

## When a supernode stops

<!-- mdbooklet:image width="100%" align="center" caption="An edge always has a second supernode ready" -->
![When a supernode is gone](svg/06_gone.svg)

**When both are gone at once**, the edge asks all others on the list, and takes the first that answers. In our tests, with a whole region dead, all went on within about three seconds.
