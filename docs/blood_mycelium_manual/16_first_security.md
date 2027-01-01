# hmycelium: safety

**What you send is sealed from end to end, and an address proves who sent it.** But this app is new, and nobody outside has reviewed it. Do not trust your life to it yet.

| What | With | From |
|---|---|---|
| a secret between two nodes | X25519 | OpenSSL 3 of the system |
| sealing a packet | AES-256-GCM, a random nonce of 96 bits for each | OpenSSL 3 |
| address, and the check of a message | BLAKE3 | the standard library of Blood |

The protocol is that of Mycelium. The choices in it are not ours, and these are its limits:

- **Nodes on the way see who talks to whom**, when, and how much. They cannot see what.
- **There is no forward secrecy.** Two nodes always have the same secret. Who gets hold of a secret key later, can read what was recorded before.
- **A packet can be sent again by somebody who recorded it.** TCP and messages notice that. A program with UDP has to do so itself.
- **Anybody can join.** Being in the network says nothing about who somebody is. Their key does.

What this app does itself:

- A packet from the network goes to the machine only when its inner sender and receiver are those of the seal.
- Errors from nodes on the way are only believed about packets that this node did send.
- The secret key is a file for its owner only (mode 600). The command line proves with it that it may manage the node. All other callers are looked up by hero_router, and need to be an administrator.
- What waits is limited, for each link and in all.

With the interface, look at [your firewall](13_first_interface.md).
