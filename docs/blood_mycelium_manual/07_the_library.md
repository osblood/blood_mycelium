# The Library

**`lib/mycelium_node` is the whole node without a program around it.** `hmycelium` is made of it, and any other program in Blood can be a node in the same way.

```blood
provide { mycelium_node.Node.Live(state, mycelium_node.new_bells()) } {
    mycelium_node.Node.become(key)
    let trouble = mycelium_node.Node.switch(.Some(mycelium_node.Settings { peers: [p.clone() for p in mycelium_node.FIRST_PEERS], discovery: true }))
    // One task runs mycelium_node.run_links(), another calls mycelium_node.look_up_names() each second.
    let answer = mycelium_node.ask(key_of_b, "backup", std.bytes.of_str("is there room?"), 30)?
}
```

`server/main.blood` is a whole example: `live`, `run` and `play`.

| You want | Use |
|---|---|
| ask, and wait for the answer | `ask` |
| send only | `tell_far`, or `send_tracked` to ask later what became of it |
| get the next message on a topic, and answer | `next_letter`, `reply` |
| wait for an answer together with other sockets | `ask_later`, `take_answer` |
| who am I, whose address is this | `Node.who`, `Node.owner` |
| what goes on | `Node.peers`, `Node.ways`, `Node.traffic`, `Node.interface` |

| File | What is in it |
|---|---|
| `wire.blood` | the bytes that go over a link |
| `routes.blood` | which way is best |
| `letters.blood` | messages |
| `packets.blood` | sealing, and the packets of the interface |
| `links.blood` | the sockets, settings, on and off |
| `quic.c`, `quic/` | links over QUIC, with the libraries ngtcp2 and picotls |
| `node.blood` | what a program uses |
| `look.blood` | the state as plain values |
| `count.blood` | the counting |
| `wires.c`, `tun.c` | what only C can reach: OpenSSL, sockets, the interface |

The first four know no sockets and no clock: time is a number that they are given. So the tests put several nodes in memory, lose packets on purpose, and let hours pass at once.
