/* The TUN interface: a network card that is a file. What the machine sends to the network is read there, one IPv6 packet at
 * a time, and what is written there comes in. Only for Linux; elsewhere every call says that it cannot (ENOSYS). */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#define NOT_HERE (-38)

#ifdef __linux__
#include <arpa/inet.h>
#include <net/if.h>
#include <linux/if_tun.h>
#include <linux/ipv6.h>
#include <linux/ipv6_route.h>
#include <linux/route.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>

static int named(struct ifreq *r, const uint8_t *name, size_t len) {
    memset(r, 0, sizeof *r);
    if (len == 0 || len >= IFNAMSIZ) return -EINVAL;
    memcpy(r->ifr_name, name, len);
    return 0;
}

/* Makes the interface, or takes the one that root made for us. It is gone again when the file is closed, unless it is kept. */
int32_t mycelium_tun_open(const uint8_t *name, size_t len) {
    struct ifreq r;
    int bad = named(&r, name, len), fd;
    if (bad) return bad;
    if ((fd = open("/dev/net/tun", O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0) return -errno;
    r.ifr_flags = IFF_TUN | IFF_NO_PI;
    if (ioctl(fd, TUNSETIFF, &r) != 0) { bad = errno; close(fd); return -bad; }
    return fd;
}

/* Gives it its address and size, and switches it on. With `bits` above 0, `net` goes over it. What is there already stays. */
int32_t mycelium_tun_set(const uint8_t *name, size_t len, const uint8_t *address, size_t address_len, const uint8_t *net, size_t net_len, int32_t bits, int32_t mtu) {
    struct ifreq r;
    int bad = named(&r, name, len), s;
    if (bad) return bad;
    if (address_len != 16 || net_len != 16) return -EINVAL;
    if ((s = socket(AF_INET6, SOCK_DGRAM | SOCK_CLOEXEC, 0)) < 0) return -errno;
    r.ifr_mtu = mtu;
    if (ioctl(s, SIOCSIFMTU, &r) != 0) goto wrong;
    if (ioctl(s, SIOCGIFFLAGS, &r) != 0) goto wrong;
    r.ifr_flags |= IFF_UP;
    if (ioctl(s, SIOCSIFFLAGS, &r) != 0) goto wrong;
    if (ioctl(s, SIOCGIFINDEX, &r) != 0) goto wrong;
    struct in6_ifreq a = {.ifr6_prefixlen = 64, .ifr6_ifindex = r.ifr_ifindex};
    memcpy(&a.ifr6_addr, address, 16);
    if (ioctl(s, SIOCSIFADDR, &a) != 0 && errno != EEXIST) goto wrong;
    if (bits > 0) {
        struct in6_rtmsg t = {.rtmsg_dst_len = (uint16_t)bits, .rtmsg_metric = 256, .rtmsg_flags = RTF_UP, .rtmsg_ifindex = r.ifr_ifindex};
        memcpy(&t.rtmsg_dst, net, 16);
        if (ioctl(s, SIOCADDRT, &t) != 0 && errno != EEXIST) goto wrong;
    }
    close(s);
    return 0;
wrong:
    bad = errno;
    close(s);
    return -bad;
}

/* Which other interface has this net already: the length of its name, or 0. Two at once would each get a part of the packets. */
int32_t mycelium_tun_other(const uint8_t *name, size_t len, const uint8_t *net, size_t net_len, int32_t bits, uint8_t *out, size_t out_len) {
    struct ifreq r;
    if (named(&r, name, len) || net_len != 16 || out_len < IFNAMSIZ) return 0;
    FILE *f = fopen("/proc/net/ipv6_route", "re");
    if (!f) return 0;
    char hex[33], dev[IFNAMSIZ + 1], want[33];
    unsigned n;
    int32_t hit = 0;
    for (int i = 0; i < 16; i++) snprintf(want + 2 * i, 3, "%02x", net[i]);
    while (!hit && fscanf(f, "%32s %x %*s %*s %*s %*s %*s %*s %*s %16s", hex, &n, dev) == 3)
        if ((int)n == bits && strcmp(hex, want) == 0 && strcmp(dev, r.ifr_name) != 0) { hit = (int32_t)strlen(dev); memcpy(out, dev, (size_t)hit); }
    fclose(f);
    return hit;
}

/* Whether it is on and has this address: 1 or 0. For one that root made. */
int32_t mycelium_tun_is(const uint8_t *name, size_t len, const uint8_t *address, size_t address_len) {
    struct ifreq r;
    int s, on, hit = 0;
    if (named(&r, name, len) || address_len != 16 || (s = socket(AF_INET6, SOCK_DGRAM | SOCK_CLOEXEC, 0)) < 0) return 0;
    on = ioctl(s, SIOCGIFFLAGS, &r) == 0 && (r.ifr_flags & IFF_UP);
    close(s);
    FILE *f = on ? fopen("/proc/net/if_inet6", "re") : NULL;
    if (!f) return 0;
    char hex[33], dev[IFNAMSIZ + 1], want[33];
    for (int i = 0; i < 16; i++) snprintf(want + 2 * i, 3, "%02x", address[i]);
    while (!hit && fscanf(f, "%32s %*s %*s %*s %*s %16s", hex, dev) == 2) hit = strcmp(hex, want) == 0 && strcmp(dev, r.ifr_name) == 0;
    fclose(f);
    return hit;
}

/* For root: an interface that stays, and that a program of `user` may take. */
int32_t mycelium_tun_keep(const uint8_t *name, size_t len, const uint8_t *user, size_t user_len) {
    char who[64] = {0};
    if (user_len == 0 || user_len >= sizeof who) return -EINVAL;
    memcpy(who, user, user_len);
    errno = 0;
    struct passwd *p = getpwnam(who);
    if (!p) return -ENOENT;
    int fd = mycelium_tun_open(name, len), bad = 0;
    if (fd < 0) return fd;
    if (ioctl(fd, TUNSETOWNER, (unsigned long)p->pw_uid) != 0 || ioctl(fd, TUNSETPERSIST, 1UL) != 0) bad = -errno;
    close(fd);
    return bad;
}
int32_t mycelium_tun_drop(const uint8_t *name, size_t len) {
    int fd = mycelium_tun_open(name, len), bad = 0;
    if (fd < 0) return fd;
    if (ioctl(fd, TUNSETPERSIST, 0UL) != 0) bad = -errno;
    close(fd);
    return bad;
}
#else
int32_t mycelium_tun_open(const uint8_t *name, size_t len) { (void)name; (void)len; return NOT_HERE; }
int32_t mycelium_tun_set(const uint8_t *name, size_t len, const uint8_t *address, size_t address_len, const uint8_t *net, size_t net_len, int32_t bits, int32_t mtu) {
    (void)name; (void)len; (void)address; (void)address_len; (void)net; (void)net_len; (void)bits; (void)mtu;
    return NOT_HERE;
}
int32_t mycelium_tun_other(const uint8_t *name, size_t len, const uint8_t *net, size_t net_len, int32_t bits, uint8_t *out, size_t out_len) {
    (void)name; (void)len; (void)net; (void)net_len; (void)bits; (void)out; (void)out_len;
    return 0;
}
int32_t mycelium_tun_is(const uint8_t *name, size_t len, const uint8_t *address, size_t address_len) { (void)name; (void)len; (void)address; (void)address_len; return 0; }
int32_t mycelium_tun_keep(const uint8_t *name, size_t len, const uint8_t *user, size_t user_len) { (void)name; (void)len; (void)user; (void)user_len; return NOT_HERE; }
int32_t mycelium_tun_drop(const uint8_t *name, size_t len) { (void)name; (void)len; return NOT_HERE; }
#endif

/* Two files that are joined, packet by packet: an interface for tests, without rights and without a machine behind it. */
int32_t mycelium_tun_pair(uint8_t *out, size_t len) {
    int fd[2];
    if (len != 8) return -EINVAL;
    if (socketpair(AF_UNIX, SOCK_DGRAM, 0, fd) != 0) return -errno;
    for (int i = 0; i < 2; i++) { fcntl(fd[i], F_SETFL, O_NONBLOCK); int32_t x = fd[i]; memcpy(out + 4 * i, &x, 4); }
    return 0;
}

/* One packet each. Neither waits: how many bytes, or -errno. */
int64_t mycelium_tun_read(int32_t fd, uint8_t *b, size_t len) {
    ssize_t n;
    do n = read(fd, b, len); while (n < 0 && errno == EINTR);
    return n < 0 ? -(int64_t)errno : n;
}
int64_t mycelium_tun_write(int32_t fd, const uint8_t *b, size_t len) {
    ssize_t n;
    do n = write(fd, b, len); while (n < 0 && errno == EINTR);
    return n < 0 ? -(int64_t)errno : n;
}
