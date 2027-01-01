/* What a packet between supernodes looks like in this prototype: IPv4, UDP, this head, and the sealed bytes of the two ends.
 * The head is in the open, so that the kernel can read it, and has a tag made with the key of the link. */
#pragma once
#define PORT 19700
#define MAGIC 0xB1
#define FROM_EDGE 0xffff
#define EDGES 1000000
#define SUPERS 4000
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
struct lane { u8 magic, hops; u16 from, to, zero; u64 dst, src, tag; };
struct peer { u32 ip; u16 port, zero; u64 k0, k1; };
struct conf { u32 me, ip, tags, ranges, anymine, sink_ip; u64 a, b; struct peer first; u8 smac[6], dmac[6]; u32 zero; };
/* The address of edge number i: any 64 bits, as a hash of a key would be. */
static inline __attribute__((always_inline)) u64 edge_of(u64 i) {
    i += 0x9e3779b97f4a7c15ull; i = (i ^ (i >> 30)) * 0xbf58476d1ce4e5b9ull; i = (i ^ (i >> 27)) * 0x94d049bb133111ebull; return i ^ (i >> 31);
}
#define ROTL(x, b) (((x) << (b)) | ((x) >> (64 - (b))))
#define ROUND do { v0 += v1; v1 = ROTL(v1, 13); v1 ^= v0; v0 = ROTL(v0, 32); v2 += v3; v3 = ROTL(v3, 16); v3 ^= v2; \
    v0 += v3; v3 = ROTL(v3, 21); v3 ^= v0; v2 += v1; v1 = ROTL(v1, 17); v1 ^= v2; v2 = ROTL(v2, 32); } while (0)
/* SipHash-2-4 over the 24 bytes of the head before the tag. */
static inline __attribute__((always_inline)) u64 tag_of(const struct peer *p, u64 a, u64 b, u64 c) {
    u64 v0 = p->k0 ^ 0x736f6d6570736575ull, v1 = p->k1 ^ 0x646f72616e646f6dull, v2 = p->k0 ^ 0x6c7967656e657261ull, v3 = p->k1 ^ 0x7465646279746573ull;
    v3 ^= a; ROUND; ROUND; v0 ^= a; v3 ^= b; ROUND; ROUND; v0 ^= b; v3 ^= c; ROUND; ROUND; v0 ^= c;
    v3 ^= 24ull << 56; ROUND; ROUND; v0 ^= 24ull << 56; v2 ^= 0xff; ROUND; ROUND; ROUND; ROUND;
    return v0 ^ v1 ^ v2 ^ v3;
}
/* A table of our own: each row of it is one line of the memory cache, with six edges. What finds no room goes in the other table. */
#define ROWS (1u << 19)
struct row { u64 edge[6]; u16 home[6]; u32 zero; };
