/* The network interface (TUN) with many packets at a time. Linux gives a long piece of TCP or UDP, and we cut it in packets as a network card does;
 * what comes in and belongs together is written as one piece again. Each packet on the network stays what it was.
 * Packets stand one after the other: 2 bytes length, the high one first, then the packet. Only for Linux. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/if_tun.h>
#include <linux/virtio_net.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/uio.h>
#ifndef TUN_F_USO4
#define TUN_F_USO4 0x20
#define TUN_F_USO6 0x40
#endif
#define TCP 6
#define UDP 17
#define GSO_UDP 5
#define VNET 10
#define PIECE 65536

static uint16_t get2(const uint8_t *b) { return (uint16_t)(b[0] << 8 | b[1]); }
static uint32_t get4(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static void put2(uint8_t *b, uint32_t x) { b[0] = (uint8_t)(x >> 8); b[1] = (uint8_t)x; }
static void put4(uint8_t *b, uint32_t x) { put2(b, x >> 16); put2(b + 2, x); }
/* The sum of the internet, not turned over yet. The bytes are added as they lie in memory. */
static uint64_t add(uint64_t sum, const uint8_t *b, size_t len) {
    while (len >= 4) { uint32_t x; memcpy(&x, b, 4); sum += x; b += 4; len -= 4; }
    if (len >= 2) { uint16_t x; memcpy(&x, b, 2); sum += x; b += 2; len -= 2; }
    if (len) { uint16_t x = 0; memcpy(&x, b, 1); sum += x; }
    return sum;
}
static uint16_t fold(uint64_t s) { while (s >> 16) s = (s & 0xffff) + (s >> 16); return (uint16_t)s; }
/* Over both addresses, the length and the protocol. */
static uint64_t pseudo(const uint8_t *ip, uint32_t len, uint8_t proto) { uint8_t t[8] = {0}; put4(t, len); t[7] = proto; return add(add(0, ip + 8, 32), t, 8); }
static void sum_into(uint8_t *at, uint64_t s, int udp) { uint16_t x = (uint16_t)~fold(s); if (udp && x == 0) x = 0xffff; memcpy(at, &x, 2); }

/* As mycelium_tun_open, for these two below. */
int32_t node_card(const uint8_t *name, size_t len) {
    struct ifreq r; int fd, size = VNET;
    memset(&r, 0, sizeof r);
    if (len == 0 || len >= IFNAMSIZ) return -EINVAL;
    memcpy(r.ifr_name, name, len);
    if ((fd = open("/dev/net/tun", O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0) return -errno;
    r.ifr_flags = IFF_TUN | IFF_NO_PI | IFF_VNET_HDR;
    if (ioctl(fd, TUNSETIFF, &r) != 0) { int bad = errno; close(fd); return -bad; }
    ioctl(fd, TUNSETVNETHDRSZ, &size);
    /* What this Linux has. Without any of it the packets come one by one. */
    if (ioctl(fd, TUNSETOFFLOAD, (unsigned long)(TUN_F_CSUM | TUN_F_TSO6 | TUN_F_TSO4 | TUN_F_USO4 | TUN_F_USO6)) != 0) ioctl(fd, TUNSETOFFLOAD, (unsigned long)(TUN_F_CSUM | TUN_F_TSO6 | TUN_F_TSO4));
    return fd;
}

/* One piece in packets: how many bytes of `out`, 0 when it is not right or does not fit. */
static size_t cut(const struct virtio_net_hdr *v, uint8_t *p, size_t n, uint8_t *out, size_t room) {
    int type = v->gso_type & ~VIRTIO_NET_HDR_GSO_ECN; size_t th = v->csum_start, so = th + v->csum_offset;
    if (n < 40 || n > 65535) return 0;
    if (type == VIRTIO_NET_HDR_GSO_NONE) {
        if (room < n + 2) return 0;
        /* The sum over the addresses stands there already. */
        if (v->flags & VIRTIO_NET_HDR_F_NEEDS_CSUM) { if (th < 40 || so + 2 > n) return 0; uint64_t s = add(0, p + th, n - th); sum_into(p + so, s, v->csum_offset == 6); }
        put2(out, (uint32_t)n); memcpy(out + 2, p, n);
        return n + 2;
    }
    int udp = type == GSO_UDP; size_t each = v->gso_size, hl, at = 0;
    if (p[0] >> 4 != 6 || (!udp && type != VIRTIO_NET_HDR_GSO_TCPV6) || th < 40 || each == 0 || th + (udp ? 8 : 20) > n) return 0;
    hl = th + (udp ? 8 : (size_t)(p[th + 12] >> 4) * 4);
    if (hl > n || (!udp && hl < th + 20) || n - hl + ((n - hl) / each + 1) * (hl + 2) > room) return 0;
    uint32_t seq = udp ? 0 : get4(p + th + 4); uint8_t flags = udp ? 0 : p[th + 13];
    for (size_t off = 0; off < n - hl; off += each) {
        size_t k = n - hl - off < each ? n - hl - off : each, whole = hl + k; uint8_t *o = out + at + 2, *t = o + th; int last = off + k == n - hl;
        put2(out + at, (uint32_t)whole); memcpy(o, p, hl); memcpy(o + hl, p + hl + off, k); put2(o + 4, (uint32_t)(whole - 40));
        if (udp) { put2(t + 4, (uint32_t)(8 + k)); put2(t + 6, 0); }
        /* FIN and PSH are for the last one, and CWR for the first. */
        else { put4(t + 4, seq + (uint32_t)off); t[13] = (uint8_t)(flags & ~(last ? 0 : 0x09) & ~(off ? 0x80 : 0)); put2(t + 16, 0); }
        sum_into(t + (udp ? 6 : 16), add(pseudo(o, (uint32_t)(whole - th), udp ? UDP : TCP), t, whole - th), udp);
        at += 2 + whole;
    }
    return at;
}
/* What the machine sends, until there is nothing or `out` is nearly full: how many bytes of it. */
int64_t node_card_read(int32_t fd, uint8_t *out, size_t len) {
    static __thread uint8_t b[VNET + PIECE]; size_t at = 0;
    while (len - at >= 2 * PIECE) {
        struct virtio_net_hdr v; ssize_t n = read(fd, b, sizeof b);
        if (n < 0) { if (errno == EINTR) continue; if (at || errno == EAGAIN) break; return -errno; }
        if (n <= VNET) continue;
        memcpy(&v, b, VNET); at += cut(&v, b + VNET, (size_t)n - VNET, out + at, len - at);
    }
    return (int64_t)at;
}

/* Whether it is TCP or UDP with something in it, and its sum is right: where its text begins, else 0. Only then it may be put together. */
static size_t text_of(const uint8_t *p, size_t n) {
    if (n < 48 || p[0] >> 4 != 6 || (size_t)get2(p + 4) + 40 != n) return 0;
    size_t hl = 0;
    if (p[6] == UDP && get2(p + 44) + 40u == n && get2(p + 46)) hl = 48;
    /* Only ACK, with or without PSH. */
    else if (p[6] == TCP && n > 60 && (p[53] & ~0x08) == 0x10) hl = 40 + (size_t)(p[52] >> 4) * 4;
    if (hl < 48 || (p[6] == TCP && hl < 60) || hl >= n) return 0;
    return fold(add(pseudo(p, (uint32_t)(n - 40), p[6]), p + 40, n - 40)) == 0xffff ? hl : 0;
}
struct packet { const uint8_t *p; size_t n, hl; };
/* Whether b is the next part of what a begins, with `sum` bytes of text so far. Linux asks the same of packets that it puts together. */
static int goes_on(const struct packet *a, const struct packet *b, size_t sum) {
    const uint8_t *p = a->p, *q = b->p; size_t hl = a->hl;
    /* All of the head of IPv6 but the length, and the ports. */
    if (b->hl != hl || b->n > a->n || hl + sum + (b->n - hl) > 65535 || memcmp(p, q, 4) || memcmp(p + 6, q + 6, 38)) return 0;
    /* Of TCP: the next bytes, the same answer, and the same options. */
    return p[6] == UDP || (get4(q + 44) == get4(p + 44) + (uint32_t)sum && memcmp(p + 48, q + 48, 5) == 0 && memcmp(p + 60, q + 60, hl - 60) == 0);
}
static int write_one(int32_t fd, const struct packet *a) {
    struct virtio_net_hdr v = {0}; struct iovec io[2] = {{&v, VNET}, {(void *)a->p, a->n}};
    return writev(fd, io, 2) >= 0;
}
/* Packets a[0..k] as one piece. */
static int write_piece(int32_t fd, const struct packet *a, int k, size_t sum) {
    const uint8_t *p = a->p; size_t hl = a->hl; int udp = p[6] == UDP; uint8_t h[100]; struct iovec io[2 + 64];
    struct virtio_net_hdr v = {.flags = VIRTIO_NET_HDR_F_NEEDS_CSUM, .gso_type = udp ? GSO_UDP : VIRTIO_NET_HDR_GSO_TCPV6, .hdr_len = (uint16_t)hl, .gso_size = (uint16_t)(a->n - hl), .csum_start = 40, .csum_offset = udp ? 6 : 16};
    uint32_t whole = (uint32_t)(hl - 40 + sum);
    memcpy(h, p, hl); put2(h + 4, whole);
    if (udp) put2(h + 44, whole); else h[53] |= a[k - 1].p[53] & 0x08;
    uint16_t x = fold(pseudo(h, whole, p[6])); memcpy(h + 40 + v.csum_offset, &x, 2);
    io[0] = (struct iovec){&v, VNET}; io[1] = (struct iovec){h, hl};
    for (int i = 0; i < k; i++) io[2 + i] = (struct iovec){(void *)(a[i].p + hl), a[i].n - hl};
    return writev(fd, io, 2 + k) >= 0;
}
/* Writes them all, in this order: how many packets went. */
int32_t node_card_write(int32_t fd, const uint8_t *b, size_t len) {
    static __thread int no_udp; /* this Linux does not take UDP in pieces: it is older than 6.2 */
    size_t at = 0; int sent = 0;
    while (at + 2 <= len) {
        struct packet a[256]; int n = 0;
        while (n < 256 && at + 2 <= len) {
            size_t k = get2(b + at);
            if (at + 2 + k > len) return sent;
            /* One that was refused is zeros. */
            if (k >= 40 && b[at + 2] >> 4 == 6) { a[n] = (struct packet){b + at + 2, k, text_of(b + at + 2, k)}; n++; }
            at += 2 + k;
        }
        for (int i = 0; i < n;) {
            int j = i + 1; size_t each = a[i].n - a[i].hl, sum = each; int udp = a[i].hl && a[i].p[6] == UDP;
            /* A shorter one, and one with PSH, is the last of its piece. */
            if (a[i].hl && !(udp && no_udp)) while (j < n && j - i < 64 && a[j - 1].n == a[i].n && (udp || !(a[j - 1].p[53] & 0x08)) && goes_on(&a[i], &a[j], sum)) { sum += a[j].n - a[j].hl; j++; }
            if (j - i > 1) {
                if (write_piece(fd, &a[i], j - i, sum)) { sent += j - i; i = j; continue; }
                if (errno == EINVAL && udp) no_udp = 1;
            }
            for (; i < j; i++) sent += write_one(fd, &a[i]);
        }
    }
    return sent;
}
#else
int32_t node_card(const uint8_t *name, size_t len) { (void)name; (void)len; return -38; }
int64_t node_card_read(int32_t fd, uint8_t *b, size_t len) { (void)fd; (void)b; (void)len; return -38; }
int32_t node_card_write(int32_t fd, const uint8_t *b, size_t len) { (void)fd; (void)b; (void)len; return -38; }
#endif
