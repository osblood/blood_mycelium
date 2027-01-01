/* What the kernel and the program beside it both know of: the head, and the rows of the tables. See head.blood and relay.blood. */
#pragma once
#define HEAD 48
#define MAGIC 0xb7
#define PACKET 1
/* Head, and the first 32 sealed bytes. */
#define COVERED 80
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
/* Numbers are with the high byte first, addresses as they stand in a packet. The tag has its low byte first. */
struct lane { u8 magic, kind, hops, zero; u32 from; u64 dst[2], src[2], tag, sealed[4]; };
struct who { u64 a, b; };
/* `in` is the key for what comes from it, `out` for what goes to it. `ip` and `port` as in a packet; 0 is nobody, or one without IPv4.
 * `over`: 0, or 1 and the number of the supernode to which goes what is for this one, and `links` of that way. */
struct hop { u32 ip; u16 port, over; u64 links; struct who in, out; };
/* An edge that has a link with us, at its place: `from` in its packets is SUPERS and the number of that. */
struct edge { struct hop hop; struct who who; };
/* `k`: the secret with which addresses become the 64 bits in the table of homes. */
struct conf { u32 me; u16 port, on; struct who k; };
#define SUPERS 65536
#define NEAR 262144
/* The homes of all edges: each row is one line of the memory cache, with six of them. What finds no room is in the table `more`. */
#define ROW_BITS 19
#define ROWS (1u << ROW_BITS)
struct row { u64 edge[6]; u16 home[6]; u32 zero; };
enum { RELAYED, BAD_TAG, NO_EDGE, HOPS, TO_PROGRAM, COUNTS };
#define IN static inline __attribute__((always_inline))
#define ROTL(x, b) (((x) << (b)) | ((x) >> (64 - (b))))
#define ROUND do { v0 += v1; v1 = ROTL(v1, 13); v1 ^= v0; v0 = ROTL(v0, 32); v2 += v3; v3 = ROTL(v3, 16); v3 ^= v2; \
    v0 += v3; v3 = ROTL(v3, 21); v3 ^= v0; v2 += v1; v1 = ROTL(v1, 17); v1 ^= v2; v2 = ROTL(v2, 32); } while (0)
#define START(k) u64 v0 = (k)->a ^ 0x736f6d6570736575ull, v1 = (k)->b ^ 0x646f72616e646f6dull, v2 = (k)->a ^ 0x6c7967656e657261ull, v3 = (k)->b ^ 0x7465646279746573ull
#define WORD(m) do { u64 w_ = (m); v3 ^= w_; ROUND; ROUND; v0 ^= w_; } while (0)
#define FINISH(n) do { WORD((u64)(n) << 56); v2 ^= 0xff; ROUND; ROUND; ROUND; ROUND; } while (0)
/* SipHash-2-4 over the 40 bytes before the tag and the 32 after it. */
IN u64 tag_of(const struct who *k, const u64 *w) {
    START(k); WORD(w[0]); WORD(w[1]); WORD(w[2]); WORD(w[3]); WORD(w[4]); WORD(w[6]); WORD(w[7]); WORD(w[8]); WORD(w[9]); FINISH(72); return v0 ^ v1 ^ v2 ^ v3;
}
/* SipHash-2-4 with 128 bits, over the tag and a number: two words of the cover, put on or taken off. */
IN void flip_two(const struct who *k, u64 tag, u64 n, u64 *a, u64 *b) {
    START(k); v1 ^= 0xee; WORD(tag); WORD(n); WORD(16ull << 56); v2 ^= 0xee; ROUND; ROUND; ROUND; ROUND;
    *a ^= v0 ^ v1 ^ v2 ^ v3; v1 ^= 0xdd; ROUND; ROUND; ROUND; ROUND; *b ^= v0 ^ v1 ^ v2 ^ v3;
}
IN void flip(const struct who *k, u64 *w) { u64 t = w[5]; flip_two(k, t, 0, &w[1], &w[2]); flip_two(k, t, 1, &w[3], &w[4]); flip_two(k, t, 2, &w[6], &w[7]); }
/* An address in the table of homes. Nobody who does not know the secret can make two that are the same. 0 is an empty place. */
IN u64 place_of(const struct who *k, const struct who *w) { START(k); WORD(w->a); WORD(w->b); FINISH(16); v0 ^= v1 ^ v2 ^ v3; return v0 ? v0 : 1; }
