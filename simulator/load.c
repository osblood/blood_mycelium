/* Traffic between all nodes of the simulator, from one program: it has a socket in the network of each of them, and one clock. So the
 * time of one way is known exactly, without an echo.
 *   load packets FILE    many small flows: for each what was lost, doubled, late, how long it took, and when nothing came
 *   load bulk FILE       TCP as fast as it goes
 * FILE: `run SECS RATE SIZE GAP_MS`, then `node NETWORK_FILE ADDRESS` for each node, and `flow FROM TO` with their numbers. RATE: packets
 * a second for each flow. A flow that is silent for more than GAP_MS is written down with the times. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define PORT 7000
#define MARK 0x6d796373u
#define BUCKETS 6800 /* each 0.25% longer than the one before, from a microsecond to 20 seconds */
#define MANY 32
#define SECONDS 600

struct node { char net[128]; struct sockaddr_in6 at; int fd; };
struct flow { int from, to; uint32_t sent, unsent, got, twice, late, top; int64_t last; uint8_t *seen; uint32_t *took; uint16_t *lost_sent, *lost_got; int gaps; int64_t gap[64][2]; double mbit; uint32_t again, rtt; uint64_t bytes, early; };
struct packet { uint32_t mark, flow, seq, zero; int64_t sent; };
static struct node *nodes; static struct flow *flows;
static int n_nodes, n_flows, size = 128, gap_ms = 300; static double secs = 10, rate = 1;
static int64_t start_at;

static int64_t now(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; }
static void die(const char *w) { perror(w); exit(1); }
static void read_all(const char *name) {
    FILE *f = fopen(name, "r"); char line[512], a[128], b[128]; int x, y;
    if (!f) die(name);
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "run %lf %lf %d %d", &secs, &rate, &size, &gap_ms) == 4) continue;
        if (sscanf(line, "node %127s %127s", a, b) == 2) {
            nodes = realloc(nodes, (size_t)(n_nodes + 1) * sizeof *nodes); struct node *n = &nodes[n_nodes++]; memset(n, 0, sizeof *n);
            strcpy(n->net, a); n->at.sin6_family = AF_INET6; n->at.sin6_port = htons(PORT);
            if (inet_pton(AF_INET6, b, &n->at.sin6_addr) != 1) { fprintf(stderr, "no address: %s\n", b); exit(2); }
        } else if (sscanf(line, "flow %d %d", &x, &y) == 2 && x < n_nodes && y < n_nodes) {
            flows = realloc(flows, (size_t)(n_flows + 1) * sizeof *flows); struct flow *o = &flows[n_flows++]; memset(o, 0, sizeof *o); o->from = x; o->to = y;
        } else { fprintf(stderr, "not known: %s", line); exit(2); }
    }
    fclose(f);
    if (secs >= SECONDS - 5 || size < (int)sizeof(struct packet) || size > 1400 || !n_flows) exit(2);
}
static void enter(const char *net) { int f = open(net, O_RDONLY | O_CLOEXEC); if (f < 0 || setns(f, CLONE_NEWNET)) die(net); close(f); }

static void hear(int n) {
    static char b[MANY][1500], c[MANY][128]; struct mmsghdr m[MANY]; struct iovec v[MANY];
    for (;;) {
        for (int i = 0; i < MANY; i++) { v[i] = (struct iovec){b[i], sizeof b[i]}; memset(&m[i], 0, sizeof m[i]); m[i].msg_hdr.msg_iov = &v[i]; m[i].msg_hdr.msg_iovlen = 1; m[i].msg_hdr.msg_control = c[i]; m[i].msg_hdr.msg_controllen = sizeof c[i]; }
        int k = recvmmsg(nodes[n].fd, m, MANY, MSG_DONTWAIT, NULL);
        for (int i = 0; i < k; i++) {
            struct packet *p = (struct packet *)b[i]; struct timespec t = {0};
            if (m[i].msg_len < sizeof *p || p->mark != MARK || p->flow >= (uint32_t)n_flows) continue;
            struct flow *f = &flows[p->flow];
            if (f->to != n || p->seq >= f->sent) continue;
            /* The moment that the kernel had it: what this program is busy with does not count. */
            for (struct cmsghdr *h = CMSG_FIRSTHDR(&m[i].msg_hdr); h; h = CMSG_NXTHDR(&m[i].msg_hdr, h)) if (h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_TIMESTAMPNS) memcpy(&t, CMSG_DATA(h), sizeof t);
            int64_t at = t.tv_sec ? t.tv_sec * 1000000000LL + t.tv_nsec : now();
            if (f->seen[p->seq / 8] >> (p->seq % 8) & 1) { f->twice++; continue; }
            f->seen[p->seq / 8] |= (uint8_t)(1 << (p->seq % 8));
            if (p->seq < f->top) f->late++; else f->top = p->seq;
            double us = (double)(at - p->sent) / 1000; int k2 = us <= 1 ? 0 : (int)(log(us) / log(1.0025));
            f->took[k2 >= BUCKETS ? BUCKETS - 1 : k2]++; f->got++; f->lost_got[(p->sent - start_at) / 1000000000]++;
            if (at - f->last > gap_ms * 1000000LL && f->gaps < 64) { f->gap[f->gaps][0] = f->last; f->gap[f->gaps++][1] = at; }
            if (at > f->last) f->last = at;
        }
        if (k < MANY) return;
    }
}
static void packets(void) {
    int e = epoll_create1(0), one = 1, room = 4 << 20, off = 0; char b[1400] = {0}; struct packet *p = (struct packet *)b; struct epoll_event ev[256];
    for (int i = 0; i < n_nodes; i++) {
        struct sockaddr_in6 me = {.sin6_family = AF_INET6, .sin6_port = htons(PORT)}; struct epoll_event x = {.events = EPOLLIN, .data.u32 = (uint32_t)i};
        enter(nodes[i].net); int fd = nodes[i].fd = socket(AF_INET6, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &off, sizeof off); setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &room, sizeof room); setsockopt(fd, SOL_SOCKET, SO_TIMESTAMPNS, &one, sizeof one);
        if (fd < 0 || bind(fd, (void *)&me, sizeof me) || epoll_ctl(e, EPOLL_CTL_ADD, fd, &x)) die("socket");
    }
    size_t each = (size_t)(secs * rate) + 2;
    for (int i = 0; i < n_flows; i++) { struct flow *f = &flows[i]; f->seen = calloc(1, each / 8 + 1); f->took = calloc(BUCKETS, 4); f->lost_sent = calloc(SECONDS, 2); f->lost_got = calloc(SECONDS, 2); }
    /* One flow after the other, in an order of chance: so what is sent is spread evenly over each second. */
    int *order = malloc((size_t)n_flows * sizeof *order); srand(7);
    for (int i = 0; i < n_flows; i++) { int k = rand() % (i + 1); order[i] = order[k]; order[k] = i; }
    double step = 1e9 / (rate * n_flows); int64_t all = (int64_t)(secs * rate) * n_flows, n = 0; start_at = now();
    for (int i = 0; i < n_flows; i++) flows[i].last = start_at;
    int64_t end = start_at + (int64_t)(secs * 1e9) + 2000000000LL;
    for (int64_t t; (t = now()) < end;) {
        for (int k = 0; n < all && start_at + (int64_t)((double)n * step) <= t && k < 64; k++, n++) {
            int i = order[n % n_flows]; struct flow *f = &flows[i]; *p = (struct packet){MARK, (uint32_t)i, f->sent, 0, now()};
            if (sendto(nodes[f->from].fd, b, (size_t)size, MSG_DONTWAIT, (void *)&nodes[f->to].at, sizeof nodes[0].at) == size) f->sent++; else f->unsent++;
            int64_t s = (p->sent - start_at) / 1000000000; if (s < SECONDS) f->lost_sent[s]++;
        }
        int k = epoll_wait(e, ev, 256, n < all && start_at + (int64_t)((double)n * step) <= now() ? 0 : 1);
        for (int i = 0; i < k; i++) hear((int)ev[i].data.u32);
    }
    printf("start %ld\n", start_at / 1000);
    for (int i = 0; i < n_flows; i++) {
        struct flow *f = &flows[i]; int64_t last = start_at + (int64_t)(secs * 1e9);
        if (last - f->last > gap_ms * 1000000LL && f->gaps < 64) { f->gap[f->gaps][0] = f->last; f->gap[f->gaps++][1] = 0; }
        printf("flow %d %d %u %u %u %u %u |", f->from, f->to, f->sent, f->unsent, f->got, f->twice, f->late);
        for (int k = 0; k < BUCKETS; k++) if (f->took[k]) printf(" %d:%u", k, f->took[k]);
        printf(" |"); for (int k = 0; k < f->gaps; k++) printf(" %ld:%ld", f->gap[k][0] / 1000, f->gap[k][1] / 1000);
        printf(" |"); for (int k = 0; k < SECONDS; k++) if (f->lost_sent[k] != f->lost_got[k]) printf(" %d:%d", k, f->lost_sent[k] - f->lost_got[k]);
        printf("\n");
    }
}
/* The first second does not count: TCP is still getting up to speed there. */
static pthread_barrier_t ready;
static void *sink(void *x) {
    struct flow *f = x; int n = (int)(f - flows), one = 1; struct sockaddr_in6 me = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)(PORT + 1 + n))}; char *b = malloc(1 << 20);
    enter(nodes[f->to].net); int ear = socket(AF_INET6, SOCK_STREAM, 0), off = 0; setsockopt(ear, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); setsockopt(ear, IPPROTO_IPV6, IPV6_V6ONLY, &off, sizeof off);
    if (bind(ear, (void *)&me, sizeof me) || listen(ear, 1)) die("bind");
    struct timeval t = {.tv_sec = (time_t)secs + 10}; setsockopt(ear, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    pthread_barrier_wait(&ready); int fd = accept(ear, NULL, NULL); if (fd < 0) return NULL;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); int64_t from = now(), last = from; ssize_t k;
    while ((k = recv(fd, b, 1 << 20, 0)) > 0) { last = now(); f->bytes += (uint64_t)k; if (last - from < 1000000000LL) f->early = f->bytes; if (last - from > (int64_t)(secs * 1e9)) break; }
    if (last - from > 1000000000LL) f->mbit = (double)(f->bytes - f->early) * 8 / ((double)(last - from) / 1e9 - 1) / 1e6;
    close(fd); close(ear); return NULL;
}
static void *source(void *x) {
    struct flow *f = x; int n = (int)(f - flows); struct sockaddr_in6 to = nodes[f->to].at; char *b = calloc(1, 1 << 18); struct tcp_info i; socklen_t l = sizeof i;
    to.sin6_port = htons((uint16_t)(PORT + 1 + n)); enter(nodes[f->from].net); pthread_barrier_wait(&ready); int fd = socket(AF_INET6, SOCK_STREAM, 0);
    struct timeval t = {.tv_sec = 10}; setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
    if (connect(fd, (void *)&to, sizeof to)) return NULL;
    int64_t end = now() + (int64_t)(secs * 1e9); while (now() < end && send(fd, b, 1 << 18, MSG_NOSIGNAL) > 0) { }
    if (!getsockopt(fd, IPPROTO_TCP, TCP_INFO, &i, &l)) { f->again = i.tcpi_total_retrans; f->rtt = i.tcpi_rtt; }
    close(fd); return NULL;
}
static void bulk(void) {
    pthread_t *t = malloc((size_t)n_flows * 2 * sizeof *t); pthread_barrier_init(&ready, NULL, (unsigned)n_flows * 2);
    for (int i = 0; i < n_flows; i++) { pthread_create(&t[i * 2], NULL, sink, &flows[i]); pthread_create(&t[i * 2 + 1], NULL, source, &flows[i]); }
    for (int i = 0; i < n_flows * 2; i++) pthread_join(t[i], NULL);
    for (int i = 0; i < n_flows; i++) printf("bulk %d %d %.1f %u %u\n", flows[i].from, flows[i].to, flows[i].mbit, flows[i].again, flows[i].rtt);
}
int main(int n, char **a) {
    if (n != 3) return 2;
    signal(13, SIG_IGN); read_all(a[2]);
    if (!strcmp(a[1], "packets")) packets(); else if (!strcmp(a[1], "bulk")) bulk(); else return 2;
    return 0;
}
