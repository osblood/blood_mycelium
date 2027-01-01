/* The same packets over TCP, for a machine whose network lets no UDP out. A bridge, in a thread of its own: packets of a TCP connection go to the UDP socket
 * of the app and back, over 127.0.0.1. So the app knows nothing of it: who comes over TCP is an address of this machine with a port of its own.
 * On the connection each packet has its length before it, 2 bytes with the high one first. All in it is sealed already, as with UDP. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#define MOST 2048
#define MAGIC 0xb7
#define BATCH 64
#define IN_ROOM 65536
#define OUT_ROOM (BATCH * (MOST + 2))
/* Who says nothing for so long is gone: an edge asks its supernode each second. */
#define SILENT 30000
#define FIRST_WORD 5000
#define CONNECT_FOR 5000
#define AGAIN 1000
#define MOST_EDGES 4000
#define MOST_OF_ONE 256

struct line { int tcp, udp, connecting, full; int64_t heard, tried; size_t in_len, out_at, out_len; uint8_t *in, *out; struct sockaddr_in6 who; int proven; };
struct bridge { pthread_t thread; int ear, wake[2], n, most; struct sockaddr_in app; struct line *all; int up; };

static int64_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void ready(int fd) { fcntl(fd, F_SETFD, FD_CLOEXEC); fcntl(fd, F_SETFL, O_NONBLOCK); }
static void quick(int fd) {
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
#ifdef TCP_NOTSENT_LOWAT
    /* What waits, waits with the app, where it is thrown away when it is too much. Else a ping would wait behind some MB. */
    int few = 131072; setsockopt(fd, IPPROTO_TCP, TCP_NOTSENT_LOWAT, &few, sizeof few);
#endif
}
/* A UDP socket at 127.0.0.1 that only talks with the app. */
static int to_app(const struct sockaddr_in *app) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0), big = 1 << 20; struct sockaddr_in me = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    if (fd < 0) return -errno;
    ready(fd); setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &big, sizeof big);
    if (bind(fd, (struct sockaddr *)&me, sizeof me) || connect(fd, (const struct sockaddr *)app, sizeof *app)) { int e = errno; close(fd); return -e; }
    return fd;
}
static void hang_up(struct bridge *b, struct line *l) {
    if (l->tcp >= 0) { close(l->tcp); if (!l->connecting) __atomic_fetch_sub(&b->up, 1, __ATOMIC_RELAXED); }
    free(l->in); free(l->out);
    l->tcp = -1; l->in = l->out = NULL; l->in_len = l->out_at = l->out_len = 0; l->connecting = l->full = l->proven = 0;
}
static int rooms(struct line *l) { l->in = malloc(IN_ROOM); l->out = malloc(OUT_ROOM); return l->in && l->out; }
/* 0: the connection is gone. */
static int push(struct line *l) {
    while (l->out_at < l->out_len) {
        ssize_t k = send(l->tcp, l->out + l->out_at, l->out_len - l->out_at, MSG_NOSIGNAL);
        if (k > 0) { l->out_at += (size_t)k; continue; }
        if (k < 0 && errno == EINTR) continue;
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { l->full = 1; return 1; }
        return 0;
    }
    l->out_at = l->out_len = 0; l->full = 0;
    return 1;
}
static int from_app(struct line *l) {
    struct pollfd p = {.fd = l->tcp, .events = POLLOUT};
    if (l->out_len) return push(l);
    if (poll(&p, 1, 0) == 1 && !(p.revents & POLLOUT)) return 0;
    if (!(p.revents & POLLOUT)) { l->full = 1; return 1; }
    l->full = 0;
    for (int i = 0; i < BATCH; i++) {
        uint8_t *at = l->out + l->out_len; ssize_t k = recv(l->udp, at + 2, MOST, 0);
        if (k < 0) break;
        if (k == 0) continue;
        at[0] = (uint8_t)(k >> 8); at[1] = (uint8_t)k; l->out_len += 2 + (size_t)k;
    }
    return push(l);
}
static int from_far(struct line *l, int64_t now) {
    ssize_t k = recv(l->tcp, l->in + l->in_len, IN_ROOM - l->in_len, 0);
    if (k < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
    if (k == 0) return 0;
    l->in_len += (size_t)k; l->heard = now;
    size_t at = 0;
    while (at + 2 <= l->in_len) {
        size_t n = (size_t)l->in[at] << 8 | l->in[at + 1];
        if (n == 0 || n > MOST) return 0;
        if (at + 2 + n > l->in_len) break;
        if (l->in[at + 2] != MAGIC) return 0;
        l->proven = 1;
        /* When the app is too busy the packet is lost, as in any network. */
        (void)!send(l->udp, l->in + at + 2, n, 0);
        at += 2 + n;
    }
    memmove(l->in, l->in + at, l->in_len - at); l->in_len -= at;
    return 1;
}
static void welcome(struct bridge *b, int64_t now) {
    for (int i = 0; i < 64; i++) {
        struct sockaddr_in6 who; socklen_t k = sizeof who; int fd = accept(b->ear, (struct sockaddr *)&who, &k), of_one = 0;
        if (fd < 0) return;
        for (int j = 0; j < b->n; j++) of_one += memcmp(&b->all[j].who.sin6_addr, &who.sin6_addr, 16) == 0;
        struct line l = {.tcp = fd, .udp = -1, .heard = now, .tried = now, .who = who};
        if (b->n >= b->most || of_one >= MOST_OF_ONE || (l.udp = to_app(&b->app)) < 0 || !rooms(&l)) { close(fd); if (l.udp >= 0) close(l.udp); free(l.in); free(l.out); continue; }
        ready(fd); quick(fd);
        b->all[b->n++] = l; __atomic_fetch_add(&b->up, 1, __ATOMIC_RELAXED);
    }
}
/* The app wants to send there, and there is no connection yet. What it sends waits in its socket until there is one, so that its first question is not lost. */
static void call(struct bridge *b, struct line *l, int64_t now) {
    /* It just failed: what is old by the next try is thrown away. */
    if (l->tried && now - l->tried < AGAIN) { uint8_t x[MOST]; while (recv(l->udp, x, sizeof x, 0) >= 0) {} return; }
    l->tried = l->heard = now;
    l->tcp = socket(AF_INET6, SOCK_STREAM, 0);
    if (l->tcp < 0) return;
    int no = 0; setsockopt(l->tcp, IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof no);
    ready(l->tcp); quick(l->tcp); l->connecting = 1;
    if (!rooms(l) || (connect(l->tcp, (struct sockaddr *)&l->who, sizeof l->who) && errno != EINPROGRESS)) hang_up(b, l);
}
static void *work(void *x) {
    struct bridge *b = x; struct pollfd *p = calloc((size_t)b->most * 2 + 2, sizeof *p);
    while (p) {
        int was = b->n;
        p[0] = (struct pollfd){.fd = b->wake[0], .events = POLLIN}; p[1] = (struct pollfd){.fd = b->ear, .events = POLLIN};
        for (int i = 0; i < was; i++) {
            struct line *l = &b->all[i];
            p[2 + 2 * i] = (struct pollfd){.fd = l->tcp, .events = (short)(l->connecting || l->full ? POLLOUT | (l->connecting ? 0 : POLLIN) : POLLIN)};
            p[3 + 2 * i] = (struct pollfd){.fd = l->connecting || l->full ? -1 : l->udp, .events = POLLIN};
        }
        poll(p, (nfds_t)(2 + 2 * was), 1000);
        if (p[0].revents) break;
        int64_t now = ms();
        for (int i = was - 1; i >= 0; i--) {
            struct line *l = &b->all[i]; short far = p[2 + 2 * i].revents, app = p[3 + 2 * i].revents; int good = 1;
            if (l->tcp < 0) { if (app) call(b, l, now); continue; }
            if (l->connecting) {
                int e = 0; socklen_t k = sizeof e;
                if (far) { good = getsockopt(l->tcp, SOL_SOCKET, SO_ERROR, &e, &k) == 0 && e == 0; if (good) { l->connecting = 0; l->heard = now; __atomic_fetch_add(&b->up, 1, __ATOMIC_RELAXED); } }
                else good = now - l->tried < CONNECT_FOR;
            } else {
                if (far & (POLLIN | POLLHUP | POLLERR)) good = from_far(l, now);
                if (good && (far & POLLOUT)) good = push(l);
                if (good && app) good = from_app(l);
                if (now - l->heard > (l->proven || b->ear < 0 ? SILENT : FIRST_WORD)) good = 0;
            }
            if (good) continue;
            hang_up(b, l);
            if (b->ear >= 0) { close(l->udp); b->all[i] = b->all[--b->n]; }
        }
        if (p[1].revents) welcome(b, now);
    }
    free(p);
    return NULL;
}
static void away(struct bridge *b) {
    for (int i = 0; i < b->n; i++) { hang_up(b, &b->all[i]); close(b->all[i].udp); }
    if (b->ear >= 0) close(b->ear);
    close(b->wake[0]); close(b->wake[1]); free(b->all); free(b);
}
static struct bridge *bridge(int32_t app, int most) {
    struct bridge *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->ear = -1; b->most = most; b->all = calloc((size_t)most, sizeof *b->all);
    b->app = (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons((uint16_t)app), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    if (!b->all || pipe(b->wake)) { free(b->all); free(b); return NULL; }
    ready(b->wake[0]); ready(b->wake[1]);
    return b;
}
static int64_t begin(struct bridge *b) {
    sigset_t all, was; sigfillset(&all); pthread_sigmask(SIG_SETMASK, &all, &was);
    int e = pthread_create(&b->thread, NULL, work, b); pthread_sigmask(SIG_SETMASK, &was, NULL);
    if (e) { away(b); return -e; }
    return (int64_t)(intptr_t)b;
}
/* Takes connections at the TCP port with the number of the UDP port of the app. */
int64_t node_tcp_open(int32_t port) {
    struct rlimit r; int most = MOST_EDGES, one = 1, no = 0;
    /* Each edge takes two files. */
    if (getrlimit(RLIMIT_NOFILE, &r) == 0) { if (r.rlim_cur < 2 * MOST_EDGES + 200) { rlim_t want = r.rlim_max < 2 * MOST_EDGES + 200 ? r.rlim_max : 2 * MOST_EDGES + 200; struct rlimit s = {want, r.rlim_max}; if (setrlimit(RLIMIT_NOFILE, &s) == 0) r.rlim_cur = want; } if (r.rlim_cur < 2 * MOST_EDGES + 200) most = r.rlim_cur > 264 ? (int)(r.rlim_cur - 200) / 2 : 32; }
    struct bridge *b = bridge(port, most); struct sockaddr_in6 at = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)port)};
    if (!b) return -ENOMEM;
    b->ear = socket(AF_INET6, SOCK_STREAM, 0);
    if (b->ear < 0) { int e = errno; away(b); return -e; }
    ready(b->ear); setsockopt(b->ear, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); setsockopt(b->ear, IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof no);
    if (bind(b->ear, (struct sockaddr *)&at, sizeof at) || listen(b->ear, 256)) { int e = errno; away(b); return -e; }
    return begin(b);
}
/* For an edge at UDP port `app`: each of `ends`, 16 bytes of address and 2 of port, gets a port at 127.0.0.1, which comes in `ports`. */
int64_t node_tcp_to(int32_t app, const uint8_t *ends, size_t len, uint8_t *ports, size_t room) {
    int n = (int)(len / 18); struct bridge *b;
    if (n == 0 || len % 18 || room < (size_t)n * 2) return -EINVAL;
    if (!(b = bridge(app, n))) return -ENOMEM;
    for (int i = 0; i < n; i++) {
        struct line *l = &b->all[i]; struct sockaddr_in me; socklen_t k = sizeof me;
        *l = (struct line){.tcp = -1, .udp = to_app(&b->app), .who = {.sin6_family = AF_INET6}};
        if (l->udp < 0) { int e = l->udp; away(b); return e; }
        b->n++;
        memcpy(&l->who.sin6_addr, ends + 18 * i, 16); memcpy(&l->who.sin6_port, ends + 18 * i + 16, 2);
        if (getsockname(l->udp, (struct sockaddr *)&me, &k)) { int e = errno; away(b); return -e; }
        memcpy(ports + 2 * i, &me.sin_port, 2);
    }
    return begin(b);
}
/* How many connections there are now. */
int32_t node_tcp_up(int64_t h) { return h > 0 ? __atomic_load_n(&((struct bridge *)(intptr_t)h)->up, __ATOMIC_RELAXED) : 0; }
void node_tcp_close(int64_t h) { if (h <= 0) return; struct bridge *b = (struct bridge *)(intptr_t)h; (void)!write(b->wake[1], "x", 1); pthread_join(b->thread, NULL); away(b); }
