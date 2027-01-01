# Safety

**Only the two machines at the ends can read what is sent. But the apps are new, and nobody from outside has reviewed them.** Do not trust your life to them yet.

<!-- mdbooklet:image width="100%" align="center" caption="One packet, seen by three" -->
![Who can see what](svg/03_who_sees.svg)

## Who can see what

<!-- mdbooklet:avoid-break-start -->
| | What you send | Which addresses talk | That something is sent, and how much |
|---|---|---|---|
| The two machines | yes | yes | yes |
| A supernode on the way | **no** | yes: it has to know where to send | yes |
| Who listens on a line to or between supernodes | **no** | **no** | yes, and the IP addresses of the machines |
| Who listens on your own network | **no** | yes | yes |
<!-- mdbooklet:avoid-break-end -->

## What a bad supernode can do

| It tries to | What happens |
|---|---|
| read a packet | it has no key for it |
| change a packet | the other edge sees it, and throws it away |
| send a packet again | each has a number, so the second one is thrown away |
| say that it is machine B | its keys do not give the address of B, so A stops |
| say that machine B is with it | only B can sign that |
| throw packets away | **it can do that.** Supernodes are on the list because you trust them to pass packets on |
| write down who talks with whom | **it can do that** |

## What you have to do yourself

- **Get the address of the other one from somebody you trust.** The network makes sure that you reach that address, and not who is behind it.
- **Get the list of supernodes in a way you trust.**
- **Decide who may come in:** see [Who may come in](05_edge.md). At first that is everybody in the network.
- **Keep the secret key to yourself.** When it is stolen, the thief can be you from then on. What was sent before stays closed to him.

## With what it is made

| For | With |
|---|---|
| agreeing on a secret | X25519, in the handshake Noise IK |
| sealing packets | AES-256-GCM, with a new key every two minutes |
| signing where an edge is | Ed25519 |
| making the address | BLAKE3 |
| covering the addresses on a line | SipHash, with a key for each line |

The first three come from OpenSSL. **The cover is there to hide addresses, and is not the seal:** who breaks it sees who talks, and still not what.
