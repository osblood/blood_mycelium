/* What does it cost to hide the addresses? Each program does the work of one relay on a packet: take the cover off and check it, put a new one on.
 * Without tables and without a route, so that only the sum is measured. See hide.c. */
#include "../../lib/fast_relay/relay.h"
#include <linux/bpf.h>
#define SEC(x) __attribute__((section(x), used))
#define XDP(n) SEC("xdp") int n(struct xdp_md *x) { u64 *w = (void *)(long)x->data; if ((void *)(w + 10) > (void *)(long)x->data_end) return XDP_DROP; struct who a = { 1, 2 }, b = { 3, 4 }; 
#define END return XDP_TX; }
/* SipHash-2-4 over 9 words: the head, and the first 32 bytes of what is sealed. */
IN u64 tag9(const struct who *k, const u64 *w) { START(k);
#pragma unroll
    for (int i = 0; i < 5; i++) WORD(w[i]);
#pragma unroll
    for (int i = 6; i < 10; i++) WORD(w[i]);
    FINISH(72); return v0 ^ v1 ^ v2 ^ v3; }
/* One word of cover. */
IN u64 one(const struct who *k, u64 t, u64 i) { START(k); WORD(t); WORD(i); FINISH(16); return v0 ^ v1 ^ v2 ^ v3; }
/* SipHash-2-4 with 128 bits, as its authors made it: two words of cover. */
IN void two(const struct who *k, u64 t, u64 i, u64 *o1, u64 *o2) { START(k); v1 ^= 0xee; WORD(t); WORD(i); WORD(16ull << 56); v2 ^= 0xee; ROUND; ROUND; ROUND; ROUND;
    *o1 ^= v0 ^ v1 ^ v2 ^ v3; v1 ^= 0xdd; ROUND; ROUND; ROUND; ROUND; *o2 ^= v0 ^ v1 ^ v2 ^ v3; }
#define R32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define QR(a, b, c, d) do { a += b; d ^= a; d = R32(d, 16); c += d; b ^= c; b = R32(b, 12); a += b; d ^= a; d = R32(d, 8); c += d; b ^= c; b = R32(b, 7); } while (0)
/* ChaCha20: one block covers all. */
IN void chacha(const struct who *k, u64 t, u64 *w, int words) {
    u32 s[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574, k->a, k->a >> 32, k->b, k->b >> 32, k->a, k->a >> 32, k->b, k->b >> 32, 0, 0, t, t >> 32 }, v[16];
    __builtin_memcpy(v, s, 64);
#pragma unroll
    for (int i = 0; i < 10; i++) { QR(v[0], v[4], v[8], v[12]); QR(v[1], v[5], v[9], v[13]); QR(v[2], v[6], v[10], v[14]); QR(v[3], v[7], v[11], v[15]);
        QR(v[0], v[5], v[10], v[15]); QR(v[1], v[6], v[11], v[12]); QR(v[2], v[7], v[8], v[13]); QR(v[3], v[4], v[9], v[14]); }
#pragma unroll
    for (int i = 0; i < 6; i++) { u64 c = (u64)(v[2 * i + 1] + s[2 * i + 1]) << 32 | (u32)(v[2 * i] + s[2 * i]); w[i < 4 ? i + 1 : i + 2] ^= c; }
}
#define A64(k, t) w[1] ^= one(k, t, 0); w[2] ^= one(k, t, 1); w[3] ^= one(k, t, 2); w[4] ^= one(k, t, 3);
#define A128(k, t) two(k, t, 0, &w[1], &w[2]); two(k, t, 1, &w[3], &w[4]);
XDP(nothing) END
XDP(now) u64 t = tag_of(&a, w); if (t == w[5]) w[6]++; w[5] = tag_of(&b, w); END
XDP(addresses_64) A64(&a, w[5]) if (tag9(&a, w) == w[5]) w[6]++; w[5] = tag9(&b, w); A64(&b, w[5]) END
XDP(addresses_128) A128(&a, w[5]) if (tag9(&a, w) == w[5]) w[6]++; w[5] = tag9(&b, w); A128(&b, w[5]) END
XDP(all_128) A128(&a, w[5]) two(&a, w[5], 2, &w[6], &w[7]); if (tag9(&a, w) == w[5]) w[6]++; w[5] = tag9(&b, w); A128(&b, w[5]) two(&b, w[5], 2, &w[6], &w[7]); END
XDP(all_chacha20) chacha(&a, w[5], w, 6); if (tag9(&a, w) == w[5]) w[6]++; w[5] = tag9(&b, w); chacha(&b, w[5], w, 6); END
char _license[] SEC("license") = "GPL";
