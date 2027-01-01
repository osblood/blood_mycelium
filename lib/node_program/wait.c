/* Waiting for many sockets at once, a bell that is a socket, and the calls on the own network over IPv6. See program.blood. */
#define _GNU_SOURCE
#include "apart.h"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <string.h>
#ifdef __linux__
#include <sys/eventfd.h>
#endif
#define GROUP "ff02::cafe"

void node_shut(int32_t fd) { close(fd); }

/* Waits for all sockets at once. Each has a number, and a socket that is closed is not waited for any more. With `edge`
 * it is told once that there is something, and not again until there is more. */
#ifdef __APPLE__
int32_t node_poll_new(void) { int fd = new_poll(); return fd < 0 ? -told(errno) : fd; }
int32_t node_watch(int32_t poll, int32_t fd, uint64_t token, int32_t edge) {
    struct kevent e[2];
    EV_SET(&e[0], fd, EVFILT_READ, EV_ADD | (edge ? EV_CLEAR : 0), 0, 0, (void *)(uintptr_t)token);
    EV_SET(&e[1], fd, EVFILT_WRITE, EV_ADD | EV_CLEAR, 0, 0, (void *)(uintptr_t)token);
    return kevent(poll, e, edge ? 2 : 1, NULL, 0, NULL) == 0 ? 0 : -told(errno);
}
/* The numbers of those with something new, eight bytes each. To read and to write are two events here; each number is told once. */
int32_t node_wait(int32_t poll, uint8_t *out, size_t len, int32_t ms) {
    struct kevent e[64];
    struct timespec t = {.tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000};
    int n = kevent(poll, NULL, 0, e, len / 8 < 64 ? (int)(len / 8) : 64, ms < 0 ? NULL : &t), k = 0;
    if (n < 0) return errno == EINTR ? 0 : -told(errno);
    for (int i = 0; i < n; i++) {
        uint64_t token = (uint64_t)(uintptr_t)e[i].udata;
        int j = 0;
        while (j < k && memcmp(out + 8 * j, &token, 8) != 0) j++;
        if (j == k) memcpy(out + 8 * k++, &token, 8);
    }
    return k;
}

/* Wakes the thread that waits for all of them: a kqueue with one event that we raise ourselves. */
int32_t node_bell(void) {
    int fd = kqueue();
    struct kevent e;
    EV_SET(&e, 1, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
    if (fd >= 0 && kevent(fd, &e, 1, NULL, 0, NULL) != 0) { int bad = errno; close(fd); return -told(bad); }
    return fd < 0 ? -told(errno) : fd;
}
void node_ring(int32_t fd) {
    struct kevent e;
    EV_SET(&e, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
    (void)kevent(fd, &e, 1, NULL, 0, NULL);
}
void node_quiet(int32_t fd) {
    struct kevent e;
    struct timespec now = {0};
    (void)kevent(fd, NULL, 0, &e, 1, &now);
}
#else
int32_t node_poll_new(void) { int fd = new_poll(); return fd < 0 ? -told(errno) : fd; }
int32_t node_watch(int32_t poll, int32_t fd, uint64_t token, int32_t edge) {
    struct epoll_event e = {.events = EPOLLIN | (edge ? EPOLLOUT | EPOLLRDHUP | EPOLLET : 0), .data.u64 = token};
    return epoll_ctl(poll, EPOLL_CTL_ADD, fd, &e) == 0 ? 0 : -errno;
}
/* The numbers of those with something new, eight bytes each. */
int32_t node_wait(int32_t poll, uint8_t *out, size_t len, int32_t ms) {
    struct epoll_event e[64];
    int n = epoll_wait(poll, e, len / 8 < 64 ? (int)(len / 8) : 64, ms);
    if (n < 0) return errno == EINTR ? 0 : -errno;
    for (int i = 0; i < n; i++) memcpy(out + 8 * i, &e[i].data.u64, 8);
    return n;
}

/* Wakes the thread that waits for all of them. */
int32_t node_bell(void) { int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC); return fd < 0 ? -errno : fd; }
void node_ring(int32_t fd) { uint64_t one = 1; ssize_t n = write(fd, &one, 8); (void)n; }
void node_quiet(int32_t fd) { uint64_t x; ssize_t n = read(fd, &x, 8); (void)n; }
#endif

/* The calls on the own network. The port is shared with other nodes on this machine, and each of them hears all calls. */
int32_t node_ear(int32_t port) {
    int fd = new_socket(AF_INET6, SOCK_DGRAM), one = 1;
    struct sockaddr_in6 at = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)port)};
    if (fd < 0) return -told(errno);
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#ifdef __APPLE__
    setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one); /* here this is what lets more than one hear them */
#endif
    setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &one, sizeof one);
    /* Another Hero on this machine is a neighbour too. */
    setsockopt(fd, IPPROTO_IPV6, IPV6_MULTICAST_LOOP, &one, sizeof one);
    if (bind(fd, (struct sockaddr *)&at, sizeof at) != 0) { int e = errno; close(fd); return -told(e); }
    return fd;
}

/* Joins on each network there is by now, and calls on each. Gives how many heard it leave. */
int32_t node_call(int32_t fd, int32_t port, const uint8_t *b, size_t len) {
    struct ifaddrs *all = NULL;
    int n = 0;
    struct ipv6_mreq m = {0};
    if (getifaddrs(&all) != 0) return -told(errno);
    inet_pton(AF_INET6, GROUP, &m.ipv6mr_multiaddr);
    for (struct ifaddrs *i = all; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET6 || !(i->ifa_flags & IFF_UP) || !(i->ifa_flags & IFF_MULTICAST) || (i->ifa_flags & (IFF_LOOPBACK | IFF_POINTOPOINT))) continue;
#ifdef __APPLE__
        /* The radio for AirDrop is no network of ours. */
        if (strncmp(i->ifa_name, "awdl", 4) == 0 || strncmp(i->ifa_name, "llw", 3) == 0) continue;
#endif
        struct sockaddr_in6 *own = (struct sockaddr_in6 *)i->ifa_addr;
        if (!IN6_IS_ADDR_LINKLOCAL(&own->sin6_addr)) continue;
        m.ipv6mr_interface = if_nametoindex(i->ifa_name);
        if (m.ipv6mr_interface == 0) continue;
        setsockopt(fd, IPPROTO_IPV6, IPV6_JOIN_GROUP, &m, sizeof m); /* a second time does nothing */
        struct sockaddr_in6 to = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)port), .sin6_addr = m.ipv6mr_multiaddr, .sin6_scope_id = m.ipv6mr_interface};
        if (sendto(fd, b, len, MSG_DONTWAIT, (struct sockaddr *)&to, sizeof to) == (ssize_t)len) n++;
    }
    freeifaddrs(all);
    return n;
}

/* One call that came: its length, who called and on which network; -errno when there is none. Only a neighbour is heard. */
int32_t node_hear(int32_t fd, uint8_t *b, size_t len, uint8_t *from, size_t from_len, uint8_t *scope, size_t scope_len) {
    struct sockaddr_in6 at;
    socklen_t n = sizeof at;
    if (from_len != 16 || scope_len != 4) return -EINVAL;
    ssize_t got = recvfrom(fd, b, len, MSG_DONTWAIT, (struct sockaddr *)&at, &n);
    if (got < 0) return -told(errno);
    if (!IN6_IS_ADDR_LINKLOCAL(&at.sin6_addr)) return 0;
    uint32_t s = htonl(at.sin6_scope_id);
    memcpy(from, &at.sin6_addr, 16);
    memcpy(scope, &s, 4);
    return (int32_t)got;
}
