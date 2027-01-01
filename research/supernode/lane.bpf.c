/* A supernode in the kernel: each packet is looked up, gets a new outer head, and leaves again, without any program. */
#include "lane.h"
#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ip.h>
#include <linux/udp.h>
#define SEC(x) __attribute__((section(x), used))
#define __uint(n, v) int (*n)[v]
#define __type(n, t) typeof(t) *n
static void *(*lookup)(void *, const void *) = (void *)1;
static u32 (*rnd)(void) = (void *)7;
static long (*redirect)(u32, u64) = (void *)23;
static long (*fib)(void *, struct bpf_fib_lookup *, int, u32) = (void *)69;
struct { __uint(type, BPF_MAP_TYPE_HASH); __uint(max_entries, 1100000); __type(key, u64); __type(value, u32); } where SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_ARRAY); __uint(max_entries, ROWS); __type(key, u32); __type(value, struct row); } rows SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_HASH); __uint(max_entries, 65536); __type(key, u64); __type(value, struct peer); } edges SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_ARRAY); __uint(max_entries, 4096); __type(key, u32); __type(value, struct peer); } supers SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_ARRAY); __uint(max_entries, 1); __type(key, u32); __type(value, struct conf); } conf SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_PERCPU_ARRAY); __uint(max_entries, 8); __type(key, u32); __type(value, u64); } counts SEC(".maps");
enum { RELAYED, NOT_OURS, BAD_TAG, NO_EDGE, NO_ROUTE, SUNK };
static inline __attribute__((always_inline)) void count(u32 i) { u64 *c = lookup(&counts, &i); if (c) *c += 1; }

/* The heads, each with its own pointer: in one packed struct the compiler would read all of it byte by byte. */
#define HEADS 74
struct heads { struct ethhdr *e; struct iphdr *i; struct udphdr *u; struct lane *l; };
#define HEADS_OF(x) { (void *)(long)(x)->data, (void *)(long)(x)->data + 14, (void *)(long)(x)->data + 34, (void *)(long)(x)->data + 42 }
static inline __attribute__((always_inline)) void sum_ip(struct iphdr *i) {
    u16 *w = (u16 *)i; u32 s = 0;
    i->check = 0;
#pragma unroll
    for (int k = 0; k < 10; k++) s += w[k];
    s = (s & 0xffff) + (s >> 16); s = (s & 0xffff) + (s >> 16); i->check = ~s;
}
static inline __attribute__((always_inline)) int home_of(struct conf *c, u64 dst, u32 *n) {
    if (c->ranges == 1) { *n = (u32)(dst >> 52) % SUPERS; return 1; }   /* the address itself says where it is */
    if (c->ranges == 2) {
        u32 i = dst & (ROWS - 1); struct row *r = lookup(&rows, &i);
#pragma unroll
        for (int k = 0; r && k < 6; k++) if (r->edge[k] == dst) { *n = r->home[k]; return 1; }
    }
    u32 *v = lookup(&where, &dst); if (v) *n = *v; return v != 0;
}
static inline __attribute__((always_inline)) int relay_it(struct xdp_md *x, struct conf *c) {
    struct heads h = HEADS_OF(x);
    if ((void *)(long)x->data + HEADS > (void *)(long)x->data_end || h.e->h_proto != __builtin_bswap16(ETH_P_IP) || h.i->ihl != 5 || h.i->protocol != 17
        || h.u->dest != __builtin_bswap16(PORT) || h.l->magic != MAGIC) { count(NOT_OURS); return XDP_PASS; }
    u64 dst = h.l->dst, src = h.l->src;
    u32 from = h.l->from;
    struct peer *p = from == FROM_EDGE ? lookup(&edges, &src) : lookup(&supers, &from);
    if (!p || p->ip != h.i->saddr || p->port != h.u->source) { count(BAD_TAG); return XDP_DROP; }
    u64 *w = (u64 *)h.l;
    if (c->tags && tag_of(p, w[0], dst, src) != h.l->tag) { count(BAD_TAG); return XDP_DROP; }
    if (h.l->hops < 2) return XDP_DROP;
    u32 n;
    if (!home_of(c, dst, &n)) { count(NO_EDGE); return XDP_DROP; }
    struct peer *to;
    if (n == c->me || (c->anymine && n > 2)) { to = lookup(&edges, &dst); if (!to) to = c->anymine ? &c->first : 0; } else to = lookup(&supers, &n);
    if (!to) { count(NO_EDGE); return XDP_DROP; }
    struct bpf_fib_lookup f = {};
    f.family = 2; f.l4_protocol = 17; f.tot_len = __builtin_bswap16(h.i->tot_len); f.ipv4_src = c->ip; f.ipv4_dst = to->ip; f.ifindex = x->ingress_ifindex;
    if (fib(x, &f, sizeof f, 0) != 0) { count(NO_ROUTE); return XDP_DROP; }
    __builtin_memcpy(h.e->h_source, f.smac, 6); __builtin_memcpy(h.e->h_dest, f.dmac, 6);
    h.i->saddr = c->ip; h.i->daddr = to->ip; h.i->ttl = 64; sum_ip(h.i);
    h.u->source = __builtin_bswap16(PORT); h.u->dest = to->port; h.u->check = 0;
    h.l->hops -= 1; h.l->from = c->me; h.l->to = n;
    if (c->tags) h.l->tag = tag_of(to, w[0], dst, src);
    count(RELAYED);
    return redirect(f.ifindex, 0);
}
static inline __attribute__((always_inline)) struct conf *my(void) { u32 z = 0; return lookup(&conf, &z); }
SEC("xdp") int relay(struct xdp_md *x) { struct conf *c = my(); return c ? relay_it(x, c) : XDP_DROP; }

/* A packet of edge a for any edge of all of them, as it comes at the first supernode. */
static inline __attribute__((always_inline)) int make(struct xdp_md *x, struct conf *c) {
    struct heads h = HEADS_OF(x);
    if ((void *)(long)x->data + HEADS > (void *)(long)x->data_end) return 0;
    __builtin_memcpy(h.e->h_source, c->smac, 6); __builtin_memcpy(h.e->h_dest, c->dmac, 6);
    h.e->h_proto = __builtin_bswap16(ETH_P_IP);
    u16 all = (u16)(x->data_end - x->data) - 14;
    *(u8 *)h.i = 0x45; h.i->tos = 0; h.i->tot_len = __builtin_bswap16(all); h.i->id = 0; h.i->frag_off = 0; h.i->ttl = 64; h.i->protocol = 17;
    h.i->saddr = c->ip; h.i->daddr = c->sink_ip; sum_ip(h.i);
    h.u->source = h.u->dest = __builtin_bswap16(PORT); h.u->len = __builtin_bswap16(all - 20); h.u->check = 0;
    h.l->magic = MAGIC; h.l->hops = 8; h.l->from = FROM_EDGE; h.l->to = 0; h.l->zero = 0;
    h.l->dst = edge_of(rnd() % EDGES); h.l->src = c->a;
    if (c->tags) h.l->tag = tag_of(&c->first, *(u64 *)h.l, h.l->dst, h.l->src);
    return 1;
}
SEC("xdp") int gen(struct xdp_md *x) { struct conf *c = my(); return c && make(x, c) ? XDP_TX : XDP_DROP; }
SEC("xdp") int sink(struct xdp_md *x) { count(SUNK); return XDP_DROP; }
SEC("xdp") int pass(struct xdp_md *x) { return XDP_PASS; }
/* For the time of one packet: making it, and making and relaying it. The difference is the relay. */
SEC("xdp") int time_make(struct xdp_md *x) { struct conf *c = my(); return c && make(x, c) ? XDP_PASS : XDP_DROP; }
SEC("xdp") int time_both(struct xdp_md *x) { struct conf *c = my(); return c && make(x, c) ? relay_it(x, c) : XDP_DROP; }
char _license[] SEC("license") = "GPL";
