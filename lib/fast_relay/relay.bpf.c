/* The rules of relay.blood, in the kernel, before it has made anything of a packet: looked up, a new head, and out again.
 * What is not plainly to be passed on goes up to the program, which has the last word. IPv4 only: IPv6 goes up too.
 * After a change: make kernel. */
#include "relay.h"
#include <linux/bpf.h>
#include <linux/if_ether.h>
#include <linux/ip.h>
#include <linux/udp.h>
#define SEC(x) __attribute__((section(x), used))
struct map_def { u32 type, key, value, entries, flags; };
static void *(*lookup)(void *, const void *) = (void *)1;
static long (*redirect)(u32, u64) = (void *)23;
static long (*fib)(void *, struct bpf_fib_lookup *, int, u32) = (void *)69;
/* relay.c makes these, and knows them by their names. */
struct map_def conf SEC("maps") = { BPF_MAP_TYPE_ARRAY, 4, sizeof(struct conf), 1, 0 };
struct map_def rows SEC("maps") = { BPF_MAP_TYPE_ARRAY, 4, sizeof(struct row), ROWS, BPF_F_MMAPABLE };
struct map_def more SEC("maps") = { BPF_MAP_TYPE_HASH, 8, 4, 262144, BPF_F_NO_PREALLOC };
struct map_def near SEC("maps") = { BPF_MAP_TYPE_HASH, sizeof(struct who), 4, NEAR, BPF_F_NO_PREALLOC };
struct map_def places SEC("maps") = { BPF_MAP_TYPE_ARRAY, 4, sizeof(struct edge), NEAR, 0 };
struct map_def supers SEC("maps") = { BPF_MAP_TYPE_ARRAY, 4, sizeof(struct hop), SUPERS, 0 };
struct map_def counts SEC("maps") = { BPF_MAP_TYPE_PERCPU_ARRAY, 4, 8, COUNTS, 0 };
#define swap16 __builtin_bswap16
#define swap32 __builtin_bswap32
IN int end(u32 what, int how) { u64 *c = lookup(&counts, &what); if (c) *c += 1; return how; }
IN void sum_ip(struct iphdr *i) {
    u16 *w = (u16 *)i; u32 s = 0;
    i->check = 0;
#pragma unroll
    for (int k = 0; k < 10; k++) s += w[k];
    s = (s & 0xffff) + (s >> 16); s = (s & 0xffff) + (s >> 16); i->check = ~s;
}
IN int home_of(const struct conf *c, const struct who *dst, u32 *n) {
    u64 p = place_of(&c->k, dst); u32 i = p & (ROWS - 1); struct row *r = lookup(&rows, &i);
    if (!r) return 0;
#pragma unroll
    for (int k = 0; k < 6; k++) if (r->edge[k] == p) { *n = r->home[k]; return 1; }
    u32 *v = lookup(&more, &p); if (v) *n = *v;
    return v != 0;
}
SEC("xdp") int relay(struct xdp_md *x) {
    void *d = (void *)(long)x->data;
    struct ethhdr *e = d; struct iphdr *i = d + 14; struct udphdr *u = d + 34; struct lane *l = d + 42;
    u32 zero = 0; struct conf *c = lookup(&conf, &zero);
    if (!c || !c->on || d + 42 + COVERED > (void *)(long)x->data_end || e->h_proto != swap16(ETH_P_IP) || i->ihl != 5 || i->protocol != 17
        || (i->frag_off & swap16(0x3fff)) || u->dest != c->port || l->magic != MAGIC || l->kind != PACKET) return XDP_PASS;
    /* What is covered is opened beside the packet: the program gets it as it came. */
    u32 from = swap32(l->from), came = from; struct edge *s = 0; struct hop *p;
    if (from < SUPERS) p = lookup(&supers, &from); else { from -= SUPERS; s = lookup(&places, &from); p = s ? &s->hop : 0; }
    if (!p || !p->ip || p->ip != i->saddr || p->port != u->source) return end(BAD_TAG, XDP_DROP);
    struct lane v = *l; u64 *w = (u64 *)&v;
    flip(&p->in, w);
    if (tag_of(&p->in, w) != v.tag || (s && (s->who.a != v.src[0] || s->who.b != v.src[1]))) return end(BAD_TAG, XDP_DROP);
    if (v.hops < 2) return end(HOPS, XDP_DROP);
    u32 n = 0, *at; struct who dst = { v.dst[0], v.dst[1] }; struct hop *to = 0;
    if (!home_of(c, &dst, &n)) return end(NO_EDGE, XDP_DROP);
    if (n != c->me) { to = lookup(&supers, &n); if (to && to->over && v.hops >= to->links + 2 && to->over - 1 != came) { n = to->over - 1; to = lookup(&supers, &n); } }
    else if ((at = lookup(&near, &dst))) { u32 k = *at; struct edge *e2 = lookup(&places, &k); if (e2 && e2->who.a == dst.a && e2->who.b == dst.b) to = &e2->hop; }
    if (!to) return end(NO_EDGE, XDP_DROP);
    /* It is reached over IPv6, or the kernel has to ask first who has the next address: the program sends this one. */
    if (!to->ip) return end(TO_PROGRAM, XDP_PASS);
    struct bpf_fib_lookup f = {};
    f.family = 2; f.l4_protocol = 17; f.tot_len = swap16(i->tot_len); f.ipv4_src = i->daddr; f.ipv4_dst = to->ip; f.ifindex = x->ingress_ifindex;
    if (fib(x, &f, sizeof f, BPF_FIB_LOOKUP_SRC) != 0) return end(TO_PROGRAM, XDP_PASS);
    __builtin_memcpy(e->h_source, f.smac, 6); __builtin_memcpy(e->h_dest, f.dmac, 6);
    i->saddr = f.ipv4_src; i->daddr = to->ip; i->ttl = 64; i->tos = 0; sum_ip(i);
    u->source = c->port; u->dest = to->port; u->check = 0;
    v.hops -= 1; v.from = swap32(c->me); v.tag = tag_of(&to->out, w); flip(&to->out, w); *l = v;
    return end(RELAYED, f.ifindex == x->ingress_ifindex ? XDP_TX : redirect(f.ifindex, 0));
}
/* For the far end of a virtual cable: the kernel only hands packets over when there is a program there too. */
SEC("xdp") int pass(struct xdp_md *x) { return XDP_PASS; }
char _license[] SEC("license") = "GPL";
