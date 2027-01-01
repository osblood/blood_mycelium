/* The other half of the prototype: fills the tables of the kernel, sends, measures, and is the same relay as an ordinary program.
 *   fill DIR ME ANYMINE TAGS RANGES MY_IP NEXT_SUPER_IP EDGE_IP SEND_TO   tables of a supernode (or of the sender)
 *   send DIR IFINDEX SECONDS SIZE | time DIR PROG IFINDEX | count DIR
 *   echo IP TAGS | ping MY_IP TO_IP N TAGS | relay ME ANYMINE TAGS MY_IP NEXT_IP EDGE_IP | fanout N BYTES | table */
#define _GNU_SOURCE
#include "lane.h"
#include <arpa/inet.h>
#include <errno.h>
#include <linux/bpf.h>
#include <net/if.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#define DIE(...) do { fprintf(stderr, __VA_ARGS__); fprintf(stderr, ": %s\n", strerror(errno)); exit(1); } while (0)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static long bpf(int c, union bpf_attr *a) { return syscall(SYS_bpf, c, a, sizeof *a); }
static int pinned(const char *dir, const char *name) { char p[200]; snprintf(p, sizeof p, "%s/%s", dir, name); union bpf_attr a = {}; a.pathname = (u64)p; int fd = bpf(BPF_OBJ_GET, &a); if (fd < 0) DIE("%s", p); return fd; }
static void put(int map, const void *k, const void *v) { union bpf_attr a = {}; a.map_fd = map; a.key = (u64)k; a.value = (u64)v; if (bpf(BPF_MAP_UPDATE_ELEM, &a)) DIE("map"); }
static const u64 A = 0x04aaaaaaaaaaaaaaull, B = 0x04bbbbbbbbbbbbbbull;
static struct peer peer_at(const char *ip) { struct peer p = { inet_addr(ip), htons(PORT), 0, 0x1122334455667788ull, 0x99aabbccddeeff00ull }; return p; }
static u32 home_of(u64 i) { return 3 + i % (SUPERS - 3); }

static void fill(char **v) {
    int where = pinned(v[0], "where"), edges = pinned(v[0], "edges"), supers = pinned(v[0], "supers"), conf = pinned(v[0], "conf");
    struct conf c = { .me = atoi(v[1]), .ip = inet_addr(v[5]), .tags = atoi(v[3]), .ranges = atoi(v[4]), .anymine = atoi(v[2]), .sink_ip = inet_addr(v[8]), .a = A, .b = B, .first = peer_at(v[7]) };
    struct peer next = peer_at(v[6]), edge = peer_at(v[7]);
    if (getenv("SMAC")) for (int i = 0; i < 6; i++) { sscanf(getenv("SMAC") + 3 * i, "%2hhx", &c.smac[i]); sscanf(getenv("DMAC") + 3 * i, "%2hhx", &c.dmac[i]); }
    for (u32 i = 0; i < SUPERS; i++) put(supers, &i, &next);
    u32 z = 0, one = 1, two = 2; put(conf, &z, &c); put(where, &A, &one); put(where, &B, &two);
    put(edges, c.me == 1 ? &A : &B, &edge);
    static u64 k[EDGES]; static u32 n[EDGES];
    for (u64 i = 0; i < EDGES; i++) { k[i] = edge_of(i); n[i] = home_of(i); }
    double t = now();
    for (u32 at = 0; at < EDGES;) { union bpf_attr a = {}; a.batch.map_fd = where; a.batch.keys = (u64)(k + at); a.batch.values = (u64)(n + at); a.batch.count = EDGES - at < 4096 ? EDGES - at : 4096; if (bpf(BPF_MAP_UPDATE_BATCH, &a)) DIE("batch"); at += a.batch.count; }
    double all = now() - t; t = now();
    for (u32 i = 0; i < 200000; i++) put(where, &k[(i * 7919ull) % EDGES], &n[(i * 7919ull) % EDGES]);
    double single = (now() - t) / 200000; int rows = pinned(v[0], "rows"), over = 0; static struct row r[ROWS]; static u32 at[ROWS]; memset(r, 0, sizeof r); t = now();
    for (u32 i = 0; i < ROWS; i++) at[i] = i;
    for (u64 i = 0; i < EDGES + 2; i++) { u64 e = i < EDGES ? k[i] : i == EDGES ? A : B; struct row *w = &r[e & (ROWS - 1)]; int s = 0; while (s < 6 && w->edge[s]) s++; if (s == 6) { over++; continue; } w->edge[s] = e; w->home[s] = i < EDGES ? n[i] : i - EDGES + 1; }
    for (u32 i = 0; i < ROWS;) { union bpf_attr a = {}; a.batch.map_fd = rows; a.batch.keys = (u64)(at + i); a.batch.values = (u64)(r + i); a.batch.count = 4096; if (bpf(BPF_MAP_UPDATE_BATCH, &a)) DIE("rows"); i += a.batch.count; }
    printf("own table: %.0f MB, made and given to the kernel in %.0f ms, %d edges found no room in it\n", sizeof r / 1e6, (now() - t) * 1e3, over);
    printf("fill: 1,000,000 rows in %.0f ms; then single changes: %.0f ns each, %.1f million/s\n", all * 1e3, single * 1e9, 1e-6 / single);
}
static void counts(const char *dir, u64 *sum) {
    int m = pinned(dir, "counts"); u64 v[256];
    for (u32 i = 0; i < 6; i++) { union bpf_attr a = {}; a.map_fd = m; a.key = (u64)&i; a.value = (u64)v; if (bpf(BPF_MAP_LOOKUP_ELEM, &a)) DIE("counts"); sum[i] = 0; for (int c = 0; c < sysconf(_SC_NPROCESSORS_CONF); c++) sum[i] += v[c]; }
}
static long run(int prog, int ifindex, int size, u32 repeat, int live, u32 *ns) {
    static u8 data[4096]; struct xdp_md x = { .data_end = size, .ingress_ifindex = ifindex };
    union bpf_attr a = {}; a.test.prog_fd = prog; a.test.data_in = (u64)data; a.test.data_size_in = size; a.test.ctx_in = (u64)&x; a.test.ctx_size_in = sizeof x; a.test.repeat = repeat;
    if (live) { a.test.flags = BPF_F_TEST_XDP_LIVE_FRAMES; a.test.batch_size = 64; }
    long r = bpf(BPF_PROG_TEST_RUN, &a); if (r) DIE("run"); if (ns) *ns = a.test.duration; return a.test.retval;
}
static int sock(const char *ip, int port) {
    int s = socket(AF_INET, SOCK_DGRAM, 0), big = 8 << 20, no = 1; struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = inet_addr(ip) };
    setsockopt(s, SOL_SOCKET, SO_RCVBUFFORCE, &big, sizeof big); setsockopt(s, SOL_SOCKET, SO_SNDBUFFORCE, &big, sizeof big); setsockopt(s, SOL_SOCKET, SO_NO_CHECK, &no, sizeof no);
    if (bind(s, (void *)&a, sizeof a)) DIE("bind %s", ip);
    return s;
}
static int by_time(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return x < y ? -1 : x > y; }

/* The table of an ordinary program: open addressing, half full. */
#define SLOTS (1u << 21)
static u64 *keys; static u32 *vals;
static void table_make(void) { keys = aligned_alloc(2 << 20, SLOTS * 8ull); vals = aligned_alloc(2 << 20, SLOTS * 4ull); memset(keys, 0, SLOTS * 8ull); memset(vals, 0, SLOTS * 4ull); }
static inline void table_put(u64 k, u32 v) { u32 i = k & (SLOTS - 1); while (keys[i] && keys[i] != k) i = (i + 1) & (SLOTS - 1); keys[i] = k; vals[i] = v; }
static inline int table_get(u64 k, u32 *v) { u32 i = k & (SLOTS - 1); while (keys[i]) { if (keys[i] == k) { *v = vals[i]; return 1; } i = (i + 1) & (SLOTS - 1); } return 0; }
static void table_fill(void) { table_make(); for (u64 i = 0; i < EDGES; i++) table_put(edge_of(i), home_of(i)); table_put(A, 1); table_put(B, 2); }

static void relay(char **v) {
    u32 me = atoi(v[0]), anymine = atoi(v[1]), tags = atoi(v[2]); struct peer next = peer_at(v[4]), edge = peer_at(v[5]); table_fill();
    int s = sock(v[3], PORT); static u8 buf[64][2048]; struct mmsghdr in[64], out[64]; struct iovec io[64], oo[64]; struct sockaddr_in from[64], to[64];
    for (int i = 0; i < 64; i++) { io[i] = (struct iovec){ buf[i], 2048 }; in[i].msg_hdr = (struct msghdr){ .msg_name = &from[i], .msg_iov = &io[i], .msg_iovlen = 1 }; }
    for (;;) {
        for (int i = 0; i < 64; i++) in[i].msg_hdr.msg_namelen = sizeof from[i];
        int n = recvmmsg(s, in, 64, MSG_WAITFORONE, 0), m = 0;
        for (int i = 0; i < n; i++) {
            struct lane *l = (void *)buf[i]; u32 h; if (in[i].msg_len < sizeof *l || l->magic != MAGIC || l->hops < 2) continue;
            struct peer *p = l->from == FROM_EDGE ? &edge : &next;
            if (from[i].sin_addr.s_addr != p->ip || from[i].sin_port != p->port || (tags && tag_of(p, *(u64 *)l, l->dst, l->src) != l->tag)) continue;
            if (!table_get(l->dst, &h)) continue;
            struct peer *q = h == me || (anymine && h > 2) ? &edge : &next;
            l->hops--; l->from = me; l->to = h; if (tags) l->tag = tag_of(q, *(u64 *)l, l->dst, l->src);
            to[m] = (struct sockaddr_in){ .sin_family = AF_INET, .sin_port = q->port, .sin_addr.s_addr = q->ip };
            oo[m] = (struct iovec){ buf[i], in[i].msg_len }; out[m].msg_hdr = (struct msghdr){ .msg_name = &to[m], .msg_namelen = sizeof to[m], .msg_iov = &oo[m], .msg_iovlen = 1 }; m++;
        }
        for (int d = 0; d < m;) { int r = sendmmsg(s, out + d, m - d, 0); if (r <= 0) break; d += r; }
    }
}
static void echo(char **v) {
    int s = sock(v[0], PORT); u8 b[2048]; struct sockaddr_in a; struct peer p = peer_at(v[0]);
    for (;;) { socklen_t n = sizeof a; int r = recvfrom(s, b, sizeof b, 0, (void *)&a, &n); struct lane *l = (void *)b; if (r < (int)sizeof *l) continue;
        u64 x = l->dst; l->dst = l->src; l->src = x; l->from = FROM_EDGE; l->hops = 8; l->tag = tag_of(&p, *(u64 *)l, l->dst, l->src); sendto(s, b, r, 0, (void *)&a, n); }
}
static void ping(char **v) {
    int s = sock(v[0], PORT), n = atoi(v[2]), lost = 0; struct peer p = peer_at(v[0]); u8 b[2048] = { 0 }; struct lane *l = (void *)b; double *t = calloc(n, 8);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = inet_addr(v[1]) }; struct timeval w = { 0, 200000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &w, sizeof w);
    int got = 0;
    for (int i = 0; i < n + 500; i++) {
        *l = (struct lane){ MAGIC, 8, FROM_EDGE, 0, 0, B, A, 0 }; l->tag = tag_of(&p, *(u64 *)l, l->dst, l->src);
        double at = now(); sendto(s, b, 96, 0, (void *)&a, sizeof a);
        if (recv(s, b, sizeof b, 0) < 0) { lost++; if (lost > 20 && !got) break; continue; }
        if (i >= 500) t[got++] = now() - at;
    }
    if (!got) { printf("ping: nothing came back\n"); exit(1); }
    qsort(t, got, 8, by_time); printf("ping: %d answers, %d lost; there and back, us: median %.1f, 99%% %.1f, 99.9%% %.1f\n", got, lost, t[got / 2] * 1e6, t[got * 99 / 100] * 1e6, t[(long)got * 999 / 1000] * 1e6);
}
/* One change told to N others, each with a socket of its own: how long until the last one has it. */
static int *all, ep; static int want; static double last;
static void *hear(void *x) { struct epoll_event e[256]; u8 b[2048]; int got = 0; while (got < want) { int n = epoll_wait(ep, e, 256, 2000); if (n <= 0) break; for (int i = 0; i < n; i++) if (recv(all[e[i].data.u32], b, sizeof b, MSG_DONTWAIT) > 0) got++; } last = now(); *(int *)x = got; return 0; }
static void fanout(int n, int size) {
    struct rlimit r = { 20000, 20000 }; setrlimit(RLIMIT_NOFILE, &r);
    want = n; all = calloc(n, 4); ep = epoll_create1(0); struct sockaddr_in *to = calloc(n, sizeof *to); struct mmsghdr *m = calloc(n, sizeof *m); static u8 b[1400]; struct iovec io = { b, size };
    for (int i = 0; i < n; i++) { all[i] = socket(AF_INET, SOCK_DGRAM, 0); if (all[i] < 0) DIE("socket"); to[i] = (struct sockaddr_in){ .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) }; if (bind(all[i], (void *)&to[i], sizeof *to)) DIE("bind"); socklen_t l = sizeof *to; getsockname(all[i], (void *)&to[i], &l);
        struct epoll_event e = { EPOLLIN, { .u32 = i } }; epoll_ctl(ep, EPOLL_CTL_ADD, all[i], &e); m[i].msg_hdr = (struct msghdr){ .msg_name = &to[i], .msg_namelen = sizeof *to, .msg_iov = &io, .msg_iovlen = 1 }; }
    int s = sock("127.0.0.1", 0); double sent[20], done[20]; int got = 0, worst = n;
    for (int k = 0; k < 20; k++) { pthread_t t; pthread_create(&t, 0, hear, &got); usleep(2000); double at = now(); for (int d = 0; d < n;) { int q = sendmmsg(s, m + d, n - d > 1024 ? 1024 : n - d, 0); if (q <= 0) DIE("send"); d += q; } sent[k] = now() - at; pthread_join(t, 0); done[k] = last - at; if (got < worst) worst = got; }
    qsort(sent, 20, 8, by_time); qsort(done, 20, 8, by_time);
    printf("fanout: %d bytes to %d others: sent in %.1f ms, all have it after %.1f ms (median of 20, without any distance); fewest that got it: %d\n", size, n, sent[10] * 1e3, done[10] * 1e3, worst);
}
static void table(void) {
    double t = now(); table_fill(); printf("table: 1,000,000 edges in %.0f MB, made in %.0f ms\n", SLOTS * 12 / 1e6, (now() - t) * 1e3);
    u64 x = 1, sum = 0; u32 v = 0; long n = 20000000; t = now();
    for (long i = 0; i < n; i++) { table_get(edge_of((x * 2654435761u + i) % EDGES), &v); x = x * 6364136223846793005ull + v + 1; sum += v; }
    double one = (now() - t) / n; t = now();
    for (long i = 0; i < n; i++) { x = x * 6364136223846793005ull + (x >> 62) + 1; sum += x; u64 k = edge_of((x * 2654435761u + i) % EDGES); sum += k; }
    double base = (now() - t) / n;
    static u32 supers[4096]; for (int i = 0; i < 4096; i++) supers[i] = i; t = now();
    for (long i = 0; i < n; i++) { v = supers[(edge_of((x * 2654435761u + i) % EDGES) >> 52)]; x = x * 6364136223846793005ull + v + 1; sum += v; }
    double range = (now() - t) / n; t = now();
    for (long i = 0; i < n / 4; i++) { x = x * 6364136223846793005ull + 1; table_put(edge_of((x >> 20) % EDGES), i & 4095); }
    printf("lookup, one after the other, at random: %.1f ns with the table, %.1f ns with a range in the address; a change: %.1f ns  (%llu)\n", (one - base) * 1e9, (range - base) * 1e9, (now() - t) / (n / 4) * 1e9, sum & 1);
}
int main(int n, char **v) {
    setvbuf(stdout, 0, _IOLBF, 0); char *w = n > 1 ? v[1] : ""; v += 2;
    if (!strcmp(w, "fill")) fill(v);
    else if (!strcmp(w, "send")) { int p = pinned(v[0], "gen"), i = atoi(v[1]), size = atoi(v[3]); double end = now() + atof(v[2]); while (now() < end) run(p, i, size, 65536, 1, 0); }
    else if (!strcmp(w, "time")) { u32 best = ~0u, ns; long r = 0; for (int k = 0; k < 3; k++) { r = run(pinned(v[0], v[1]), atoi(v[2]), 1000, 1000000, 0, &ns); if (ns < best) best = ns; } printf("%u %ld\n", best, r); }
    else if (!strcmp(w, "count")) { u64 c[6]; counts(v[0], c); printf("%llu %llu %llu %llu %llu %llu\n", c[0], c[1], c[2], c[3], c[4], c[5]); }
    else if (!strcmp(w, "echo")) echo(v); else if (!strcmp(w, "ping")) ping(v); else if (!strcmp(w, "relay")) relay(v);
    else if (!strcmp(w, "fanout")) fanout(atoi(v[0]), atoi(v[1])); else if (!strcmp(w, "table")) table(); else return 2;
    return 0;
}
