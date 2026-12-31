# Measured

**On one machine a node carries about 900 Mbit/s of TCP over TCP links — and over 2,000 Mbit/s over QUIC links — for ~3.5–4 seconds of processor time per GB.** The Rust program was measured beside it, in the same minutes.

```chart
type   = "bar"
title  = "Overlay Throughput (Mbit/s, 1-Core Nodes — Higher is Better)"
height = 360
x      = ["TCP Near (1s)", "TCP Near (8s)", "TCP Far (1s)", "QUIC Near (1s)", "QUIC Far (1s)", "QUIC Far (8s)"]

[[series]]
name = "blood_mycelium"
data = [896, 904, 214, 2033, 369, 465]

[[series]]
name = "Rust mycelium"
data = [158, 131, 172, 273, 103, 37]

[[series]]
name = "Blood to Rust"
data = [168, 257, 221, 277, 281, 278]
```

<!-- mdbooklet:avoid-break-start -->
| Near: one core for each node | blood | Rust | blood to Rust | no node between |
|---|---|---|---|---|
| TCP, one stream, Mbit/s | 896 | 158 | 168 | 54,537 |
| TCP, eight streams, Mbit/s | 904 | 131 | 257 | 86,634 |
| packets of 64 bytes that arrive, each second | 264,651 | 35,617 | 60,333 | 180,838 |
| 64 bytes there and back, µs | 77 | 269 | 107 | 18 |
| the slowest 1% of those, µs | 1,532 | 3,112 | 290 | 38 |
| 64 bytes there and back while TCP runs, µs | 3,967 | 74,649 | 61,916 | 21 |
| processor time for a GB, sending node, s | 3.9 | 56.5 | 4.3 | |
| processor time for a GB, receiving node, s | 3.8 | 53.9 | 48.3 | |
<!-- mdbooklet:avoid-break-end -->

<!-- mdbooklet:avoid-break-start -->
| Far: 20 ms there and back, 1 packet of 1000 lost each way | blood | Rust | blood to Rust | no node between |
|---|---|---|---|---|
| TCP, one stream, Mbit/s | 214 | 172 | 221 | 761 |
| TCP, eight streams, Mbit/s | 271 | 174 | 244 | 6,041 |
| 64 bytes there and back, ms | 20.2 | 20.8 | 20.4 | 20.1 |
| the same while TCP runs, ms | 22 | 74 | 109 | 20 |
| the slowest 1% of those, ms | **246** | 98 | 143 | 39 |
<!-- mdbooklet:avoid-break-end -->

<!-- mdbooklet:page-break -->
<!-- mdbooklet:avoid-break-start -->
| Messages, between two blood nodes | Near | Far |
|---|---|---|
| 64 bytes there and back | 0.27 ms | 20.3 ms |
| 16 MiB there and back, Mbit/s, both ways counted | 1,513 | 430 |
<!-- mdbooklet:avoid-break-end -->

## What it says

- **Three cores for each node make it little faster**: 949 Mbit/s with one stream, 1,503 with eight. One task does the work. The Rust program had 224 and 229.
- **Over a distance the link sets the limit, not the program.** All packets between two nodes go through one TCP link. When that loses a packet, all that comes after it waits. That also makes the slowest 1% slow, and there the Rust program did better.
- **Memory**: 12 MB when only packets went through, 87 MB after some messages of 16 MiB. The Rust program had 29 MB, but got no such messages.
- **The program** is 2 MB, and uses OpenSSL of the system. The Rust one is 41 MB with all it does more.

## How it was measured

On 30 December 2026, with an AMD Ryzen 7 7700 (8 cores), and `mycelium_server` 0.7.10. Six containers on one network, each node with an interface. The setups take turns, three rounds. Each number is the median.

**Read it with care:**

- Other work ran on the machine: load 21 and 12 on 16 threads. About half an hour before, with less load, the near test gave 1,868 Mbit/s for blood (before a change that keeps less memory) and 150 for Rust. The test between root and a user, without cores of their own, gives up to 2,100 for blood. Between runs the numbers differ by a factor of two; the order did not change.
- Sender and receiver are on one machine. With real network cards it was not measured.
- Without a node, packets of 64 bytes are limited by the program that receives them. So "no node between" is no upper limit there.
- We do not know why the Rust program needs so much processor time here. It may do better in other conditions.

`make performance` does it again, in 12 minutes. All rounds, with lowest and highest, go to `target/performance_*.json`.

<!-- mdbooklet:page-break -->
## Over QUIC

The same boxes, with links over QUIC on 30 December 2026: median of three rounds. In "Rust to Blood" the Rust node sends. `python3 performance_test/run.py far 3 quic` measures it again.

<!-- mdbooklet:avoid-break-start -->
| | Blood | Rust | Blood to Rust | Rust to Blood |
|---|---|---|---|---|
| near: TCP, one stream, Mbit/s | 2,033 | 273 | 277 | 252 |
| near: 64 bytes there and back, µs | 43 | 201 | 124 | 121 |
| near: packets of 64 bytes that arrive, each second | 463,000 | 64,800 | 72,300 | 64,800 |
| far, 20 ms and 0.1% lost: TCP, one stream, Mbit/s | 369 | 103 | 281 | 80 |
| far: eight streams, Mbit/s | 465 | 37 | 278 | 50 |
| processor time for a GB, near, sending node, s | 3.5 | 37 | 3.9 | 46 |
<!-- mdbooklet:avoid-break-end -->

- **On a line that loses packets the sender decides.** The Rust program slows down at each packet that is lost. This one measures how much the line can take (BBR), and goes on.
- A node that is killed and starts again is linked again after about two seconds: it tells the others that it does not know them any more.
