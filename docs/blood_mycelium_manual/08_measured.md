# How fast it is

**Between two machines that are close, 19.3 Gbit/s goes straight, and 7.5 Gbit/s over two supernodes. On a line between countries the line itself is the limit, and not the network.**

All of this was measured on one machine, with each app in a container of its own. So it shows what the apps can do. Between real machines your line decides, and the distance. Each number is the middle one of three rounds; where the rounds differ much, the lowest and highest stand beside it. Other work ran on the machine too.

## One connection, close by

```chart
type = "bar"
title = "One TCP connection"
x = ["straight", "over two supernodes", "hmycelium, the node of before"]
y_label = "Gbit/s"

[[series]]
name = "Gbit/s"
data = [19.3, 7.5, 0.9]
```

<!-- mdbooklet:avoid-break-start -->
| Way | TCP, one connection | Ping, half of them | Ping, 99 of 100 |
|---|---|---|---|
| no network of ours: the bare containers | 48.7 Gbit/s (37.6 Gbit/s to 50.2 Gbit/s) | 0.01 ms | 0.03 ms |
| straight | 19.3 Gbit/s (12.9 Gbit/s to 19.3 Gbit/s) | 0.06 ms | 0.10 ms |
| over two supernodes | 7.5 Gbit/s | 0.10 ms | 0.15 ms |
| `hmycelium`, the node of before, over QUIC | 912 Mbit/s (320 Mbit/s to 936 Mbit/s) | 0.11 ms | 0.17 ms |
<!-- mdbooklet:avoid-break-end -->

**The new edge is 21 times as fast as `hmycelium` here.** It seals many packets at once, on two processor cores.

For twenty seconds on end, over two supernodes: between 4.8 Gbit/s and 6.7 Gbit/s in each second.

## Many connections at once

<!-- mdbooklet:avoid-break-start -->
| Connections | Straight | Over two supernodes |
|---|---|---|
| 1 | 19.3 Gbit/s (12.9 Gbit/s to 19.3 Gbit/s) | 7.5 Gbit/s |
| 2 | 19.1 Gbit/s | 6.7 Gbit/s |
| 4 | 18.3 Gbit/s | 6.7 Gbit/s |
| 8 | 17.4 Gbit/s | 7.8 Gbit/s (6.1 Gbit/s to 8.0 Gbit/s) |
| 16 | 16.8 Gbit/s | 7.9 Gbit/s |
| 32 | 16.6 Gbit/s | 7.7 Gbit/s (5.9 Gbit/s to 8.4 Gbit/s) |
| 64 | 15.8 Gbit/s | 7.7 Gbit/s (6.0 Gbit/s to 7.9 Gbit/s) |
<!-- mdbooklet:avoid-break-end -->

This is for all connections together. One already gets what the edge can do, so more of them do not make it faster, and with 64 it goes on working.

## Small packets and large ones

UDP, sent as fast as it goes. This is hard on purpose: real apps send slower.

<!-- mdbooklet:avoid-break-start -->
| Bytes in a packet | Straight: arrives | lost | Over two: arrives | lost |
|---|---|---|---|---|
| 64 | 392 Mbit/s | 0.7% | 297 Mbit/s (295 Mbit/s to 385 Mbit/s) | 8.2% |
| 256 | 1.6 Gbit/s | 0.6% | 1.2 Gbit/s (1.2 Gbit/s to 1.5 Gbit/s) | 8.0% |
| 512 | 3.0 Gbit/s | 0.8% | 2.4 Gbit/s (2.2 Gbit/s to 3.0 Gbit/s) | 7.0% |
| 1200 | 7.0 Gbit/s | 0.7% | 5.0 Gbit/s (4.8 Gbit/s to 6.8 Gbit/s) | 11.7% |
<!-- mdbooklet:avoid-break-end -->

**Small packets cost as much work as large ones**, so less arrives. What is lost here is what the receiver could not take in time. A call or a game sends 50 to 100 packets in a second; that is far from any limit here.

## A ping while much is sent

<!-- mdbooklet:avoid-break-start -->
| Way | Nothing else | While TCP sends all it can | 99 of 100 |
|---|---|---|---|
| straight | 0.06 ms | 1.65 ms | 2.38 ms |
| over two supernodes | 0.10 ms | 3.84 ms | 8.86 ms |
<!-- mdbooklet:avoid-break-end -->

So a large copy makes others wait for some thousandths of a second. You do not feel that when you type.

## What it costs

Seconds of one processor core for 1 GB:

<!-- mdbooklet:avoid-break-start -->
| Way | Edge that sends | Edge that receives | Each supernode |
|---|---|---|---|
| straight | 0.58 s | 0.60 s | none |
| over two supernodes | 0.74 s | 0.96 s | 0.80 s |
<!-- mdbooklet:avoid-break-end -->

**A supernode works about as hard as an edge**, though it opens and seals nothing: it has to take in each packet and send it again. When the kernel does that, the packets never reach the app: see [A supernode](06_supernode.md).

## Far away

A line of 1 Gbit/s, slow and with packets that get lost, made by Linux. First bare, then with our network over the same line.

<!-- mdbooklet:avoid-break-start -->
| There and back | Connections | Bare line | Straight | Over two supernodes |
|---|---|---|---|---|
| 20 ms, nothing lost | 1 | 705 Mbit/s | 834 Mbit/s | 827 Mbit/s |
| 20 ms, nothing lost | 8 | 933 Mbit/s | 838 Mbit/s | 845 Mbit/s |
| 20 ms, 0.1% lost | 1 | 39 Mbit/s (37 Mbit/s to 72 Mbit/s) | 47 Mbit/s (34 Mbit/s to 50 Mbit/s) | 38 Mbit/s (33 Mbit/s to 61 Mbit/s) |
| 20 ms, 0.1% lost | 8 | 305 Mbit/s | 234 Mbit/s | 270 Mbit/s (208 Mbit/s to 280 Mbit/s) |
| 20 ms, 1% lost | 1 | 8 Mbit/s (6 Mbit/s to 9 Mbit/s) | 5 Mbit/s (5 Mbit/s to 8 Mbit/s) | 6 Mbit/s |
| 20 ms, 1% lost | 8 | 62 Mbit/s | 54 Mbit/s | 50 Mbit/s |
| 100 ms, 0.1% lost | 1 | 38 Mbit/s (4 Mbit/s to 46 Mbit/s) | 27 Mbit/s (8 Mbit/s to 32 Mbit/s) | 22 Mbit/s (15 Mbit/s to 38 Mbit/s) |
| 100 ms, 0.1% lost | 8 | 216 Mbit/s (148 Mbit/s to 224 Mbit/s) | 200 Mbit/s (118 Mbit/s to 222 Mbit/s) | 194 Mbit/s (172 Mbit/s to 246 Mbit/s) |
<!-- mdbooklet:avoid-break-end -->

**Lost packets are what makes a far line slow, with our network and without it.** TCP slows down at each one. More connections help then.

## The first packet

The first packet to a machine waits until both have made a key together. On a line of 20 ms there and back:

<!-- mdbooklet:avoid-break-start -->
| Way | First ping | The ones after it |
|---|---|---|
| straight | 41 ms | 20 ms |
| over two supernodes | 62 ms | 20 ms |
<!-- mdbooklet:avoid-break-end -->

## With 20 supernodes and 100 edges

On a small internet of our own, with distances as between continents, in January 2027:

<!-- mdbooklet:avoid-break-start -->
|  | Result |
|---|---|
| over two supernodes, beside the line itself | 1.3 ms more |
| a supernode is killed: how long is it silent | 2.2 to 2.9 seconds |
| a supernode is stopped in the normal way | nobody is silent |
| memory of one edge | 3 MB |
| memory of one supernode | 1 MB |
<!-- mdbooklet:avoid-break-end -->

## What is not measured

**Two real machines with a real network card between them, and the internet.** When you try it, tell us.
