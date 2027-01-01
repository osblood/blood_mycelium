/* One socket for IPv6 and IPv4, many packets with one call, and the clocks. See udp.blood.
 * Packets stand one after the other: 2 bytes length, 2 port, 16 address, 4 network, then the packet. Numbers with the high byte first. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#define MANY 64
#define MOST 2048
#define HEAD 24

int32_t node_udp(int32_t port) {
    int fd = socket(AF_INET6, SOCK_DGRAM, 0), no = 0, big = 8 << 20;
    struct sockaddr_in6 at = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)port)};
    if (fd < 0) return -errno;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, O_NONBLOCK);
    setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof no);
#ifdef __linux__
    if (setsockopt(fd, SOL_SOCKET, SO_RCVBUFFORCE, &big, sizeof big)) setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &big, sizeof big);
    if (setsockopt(fd, SOL_SOCKET, SO_SNDBUFFORCE, &big, sizeof big)) setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &big, sizeof big);
#else
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &big, sizeof big);
#endif
    if (bind(fd, (struct sockaddr *)&at, sizeof at)) { int e = errno; close(fd); return -e; }
    return fd;
}
int32_t node_port(int32_t fd) { struct sockaddr_in6 at; socklen_t n = sizeof at; return getsockname(fd, (struct sockaddr *)&at, &n) ? 0 : ntohs(at.sin6_port); }

static void head(uint8_t *b, size_t len, const struct sockaddr_in6 *a) {
    uint16_t l = htons((uint16_t)len); uint32_t s = htonl(a->sin6_scope_id);
    memcpy(b, &l, 2); memcpy(b + 2, &a->sin6_port, 2); memcpy(b + 4, &a->sin6_addr, 16); memcpy(b + 20, &s, 4);
}
/* What came, up to 64 packets: how many bytes of `out`. 0: nothing. */
int64_t node_recv(int32_t fd, uint8_t *out, size_t len) {
    size_t at = 0;
#ifdef __linux__
    static __thread uint8_t room[MANY][MOST];
    struct sockaddr_in6 from[MANY]; struct iovec v[MANY]; struct mmsghdr m[MANY];
    if (len < MANY * (MOST + HEAD)) return -EINVAL;
    for (int i = 0; i < MANY; i++) { v[i] = (struct iovec){room[i], MOST}; m[i].msg_hdr = (struct msghdr){.msg_name = &from[i], .msg_namelen = sizeof from[i], .msg_iov = &v[i], .msg_iovlen = 1}; }
    int n = recvmmsg(fd, m, MANY, MSG_DONTWAIT, NULL);
    if (n < 0) return errno == EAGAIN || errno == EINTR ? 0 : -errno;
    for (int i = 0; i < n; i++) {
        if (m[i].msg_hdr.msg_flags & MSG_TRUNC) continue;
        head(out + at, m[i].msg_len, &from[i]); memcpy(out + at + HEAD, room[i], m[i].msg_len); at += HEAD + m[i].msg_len;
    }
#else
    for (int i = 0; i < MANY && at + HEAD + MOST <= len; i++) {
        struct sockaddr_in6 from; socklen_t k = sizeof from;
        ssize_t n = recvfrom(fd, out + at + HEAD, MOST, MSG_DONTWAIT, (struct sockaddr *)&from, &k);
        if (n < 0) break;
        head(out + at, (size_t)n, &from); at += HEAD + (size_t)n;
    }
#endif
    return (int64_t)at;
}
/* How many of them went. One that cannot go is left out: the network may lose packets. */
int32_t node_send(int32_t fd, const uint8_t *b, size_t len) {
    size_t at = 0; int sent = 0;
    while (at + HEAD <= len) {
        struct sockaddr_in6 to[MANY]; struct iovec v[MANY]; int n = 0;
#ifdef __linux__
        struct mmsghdr m[MANY];
#endif
        for (; n < MANY && at + HEAD <= len; n++) {
            uint16_t l; uint32_t s;
            memcpy(&l, b + at, 2); memcpy(&s, b + at + 20, 4); l = ntohs(l);
            if (at + HEAD + l > len) return sent;
            to[n] = (struct sockaddr_in6){.sin6_family = AF_INET6, .sin6_scope_id = ntohl(s)};
            memcpy(&to[n].sin6_port, b + at + 2, 2); memcpy(&to[n].sin6_addr, b + at + 4, 16);
            v[n] = (struct iovec){(void *)(b + at + HEAD), l};
#ifdef __linux__
            m[n].msg_hdr = (struct msghdr){.msg_name = &to[n], .msg_namelen = sizeof to[n], .msg_iov = &v[n], .msg_iovlen = 1};
#endif
            at += HEAD + l;
        }
#ifdef __linux__
        for (int d = 0; d < n;) { int k = sendmmsg(fd, m + d, (unsigned)(n - d), MSG_DONTWAIT); if (k > 0) { sent += k; d += k; } else if (errno != EINTR) d++; }
#else
        for (int i = 0; i < n; i++) if (sendto(fd, v[i].iov_base, v[i].iov_len, MSG_DONTWAIT, (struct sockaddr *)&to[i], sizeof to[i]) >= 0) sent++;
#endif
    }
    return sent;
}
/* Microseconds that only go forward, and nanoseconds of the real time. */
int64_t node_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000; }
int64_t node_wall(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec; }
/* A request to stop ends the loop and not the program, so that it can say goodbye. */
static volatile sig_atomic_t stop;
static void on_stop(int s) { (void)s; stop = 1; }
void node_begin(void) { struct sigaction a = {.sa_handler = on_stop}; sigaction(SIGTERM, &a, NULL); sigaction(SIGINT, &a, NULL); signal(SIGPIPE, SIG_IGN); }
int32_t node_stopped(void) { return stop; }
/* A file that only its owner can read, and that is not there yet. */
int32_t node_keep(const uint8_t *path, size_t path_len, const uint8_t *b, size_t len) {
    char p[4096];
    if (path_len >= sizeof p) return -EINVAL;
    memcpy(p, path, path_len); p[path_len] = 0;
    int fd = open(p, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600), bad = 0;
    if (fd < 0) return -errno;
    if (write(fd, b, len) != (ssize_t)len || fsync(fd)) bad = -EIO;
    close(fd);
    return bad;
}
