# Messages

**A message goes from a program on one machine to a program on another, up to 16 MiB, and can be answered.** No interface, no ports, no root. The node cuts it in packets, sends again what gets lost, and puts it together at the other side.

A message has a **topic**: a word on which both programs agree. Who reads that topic gets it.

```bash
# On machine B: wait 60 seconds for a message
hmycelium receive backup 60

# On machine A: send, and wait 30 seconds for an answer
hmycelium send <key of B> backup "is there room for 20 GB?" 30

# On machine B, with the number and key that receive showed
hmycelium reply 53d8bca9b0ee75fd <key of A> "yes"
```

## What to know

- **A topic is closed until somebody reads it**, and stays open for a minute after that. A message on a closed topic is not taken; it is tried again until its time is over. For a program that is not always there: `hmycelium set topics backup,news`.
- **A message is given once**, to the first who asks.
- **The key with a message is real.** Nobody can send in the name of another node. What that node may do, your program decides.
- Messages wait in memory. After a new start of the node they are gone.

<!-- mdbooklet:avoid-break-start -->
| Limit | Value |
|---|---|
| one message | 16 MiB |
| waiting to be read | 10,000 for each topic, 256 MiB in all |
| a topic | 255 bytes |
| waiting for an answer | 300 seconds with one call |
<!-- mdbooklet:avoid-break-end -->

## From a program

The same is in the methods `message_send`, `message_next`, `message_reply` and `message_state`, through hero_router as every Hero service: see [Methods](05_methods.md). The content is base64 there. `message_state` says how far a message is: `sending`, `received`, `read` or `failed`.
