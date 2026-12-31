/* Links over QUIC, as Mycelium has them: one UDP socket with all connections, each with one stream that the side that
 * dialled opens. Frames of the node go on that stream, and a packet with data goes as a datagram when it fits in one.
 * The protocol itself is ngtcp2, its TLS is picotls, and the ciphers are those of OpenSSL: see quic/README.md.
 *
 * Nobody is trusted for his certificate, as in the Rust program: it says nothing about who a node is. Packets between nodes
 * are sealed with the keys of the nodes themselves, inside of this.
 *
 * All functions are for one thread at a time; the node calls them under its lock. The node waits for one descriptor: it is
 * a poll of its own, with the socket and a timer in it. */
#define _GNU_SOURCE
#define __APPLE_USE_RFC_3542
#include "apart.h"
#include <netinet/in.h>
#include <netinet/udp.h>
#include <ngtcp2/ngtcp2.h>
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_picotls.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/x509v3.h>
#include <picotls.h>
#include <picotls/openssl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <sys/timerfd.h>
#ifndef UDP_SEGMENT
#define UDP_SEGMENT 103
#endif
#ifndef UDP_GRO
#define UDP_GRO 104
#endif
#endif

#define SEC NGTCP2_SECONDS
#define CID 8
/* The numbers of links over QUIC begin here: see links.blood. The lowest bits say which place, the others which use of it. */
#define FIRST (1ULL << 60)
#define PLACES 2048
/* So many that came may be shaking hands. From half of the first number on they first have to show that they are where they say. */
#define HALF_MOST 128
#define HALF_FREE 8
#define SHAKE_FOR (10 * SEC)
#define RESETS 100 /* each second */

#define BATCH 16
#define ROUNDS 32
#define PACKET 65536
#define WINDOW (10u << 20)
#define DATAGRAMS (512u << 10)
#define STREAM_WAITS (512u << 10)
#define STREAM_MOST (12u << 20)
#define PIECE 65536

enum { UP = 1, STREAM = 2, DATAGRAM = 3, GONE = 4 };

typedef struct sockaddr_in6 addr6;

struct piece { struct piece *next; size_t len; uint8_t b[PIECE]; };
struct name { struct name *next; struct conn *c; ngtcp2_cid id; };

struct conn {
    ngtcp2_conn *q;
    ngtcp2_crypto_conn_ref ref;
    ngtcp2_crypto_picotls_ctx tls;
    ptls_raw_extension_t more[2];
    struct quic *of;
    uint64_t token;
    addr6 there, here;
    ngtcp2_tstamp born, due;
    int64_t stream;
    int inbound, up, dead, dirty, blocked, turn;
    /* The stream: what was not acknowledged yet, from `at`; and from where it was not sent yet. */
    struct piece *first, *last, *next;
    size_t first_at, next_at, held, unsent;
    /* Datagrams that wait: two bytes of length before each. */
    uint8_t *dg;
    size_t dg_at, dg_end, dg_room;
    /* A batch that the socket did not take. */
    uint8_t *kept;
    size_t kept_len, kept_each;
    addr6 kept_to, kept_from;
};

struct quic {
    int poll, sock, timer, port, plain;
    ngtcp2_tstamp timer_at, reset_from;
    int resets, half, soon;
    uint64_t uses, salt;
    uint8_t secret[32];
    ptls_context_t server, client;
    ptls_openssl_sign_certificate_t sign;
    ptls_iovec_t cert;
    struct conn *at[PLACES];
    int places; /* so many of them were ever used */
    struct name *names[4096];
    /* What came, for the node: see put_record. */
    uint8_t *in;
    size_t in_at, in_end, in_room;
    uint8_t out[PACKET];
    uint8_t room[BATCH][PACKET];
};

static ngtcp2_tstamp now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * SEC + (uint64_t)t.tv_nsec;
}

/* What the node reads: the number of the link, which kind of thing it is, how long it is, and the thing. */
static int put_record(struct quic *q, uint64_t token, uint32_t kind, const uint8_t *b, size_t n) {
    uint32_t len = (uint32_t)n;
    if (q->in_at == q->in_end) q->in_at = q->in_end = 0;
    if (q->in_room - q->in_end < n + 16) {
        size_t room = q->in_room ? q->in_room : 1 << 18;
        while (room < q->in_end + n + 16) room *= 2;
        uint8_t *p = realloc(q->in, room);
        if (!p) return -1;
        q->in = p;
        q->in_room = room;
    }
    uint8_t *p = q->in + q->in_end;
    memcpy(p, &token, 8);
    memcpy(p + 8, &kind, 4);
    memcpy(p + 12, &len, 4);
    if (n) memcpy(p + 16, b, n);
    q->in_end += 16 + n;
    return 0;
}

/* Names of connections, by which a packet finds its own. */

static unsigned slot(const struct quic *q, const uint8_t *id, size_t n) {
    uint64_t x = 0, y = 0;
    memcpy(&x, id, n < 8 ? n : 8);
    if (n > 8) memcpy(&y, id + 8, n - 8 < 8 ? n - 8 : 8);
    x = (x ^ q->salt) * 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 32) ^ y) * (q->salt | 1);
    return (unsigned)(x >> 52);
}
static struct conn *find(const struct quic *q, const uint8_t *id, size_t n) {
    for (struct name *i = q->names[slot(q, id, n)]; i; i = i->next)
        if (i->id.datalen == n && memcmp(i->id.data, id, n) == 0) return i->c;
    return NULL;
}
static int call_it(struct conn *c, const ngtcp2_cid *id) {
    struct name *n = malloc(sizeof *n), **at = &c->of->names[slot(c->of, id->data, id->datalen)];
    if (!n) return -1;
    *n = (struct name){.next = *at, .c = c, .id = *id};
    *at = n;
    return 0;
}
static void forget_name(struct quic *q, const ngtcp2_cid *id) {
    for (struct name **i = &q->names[slot(q, id->data, id->datalen)]; *i; i = &(*i)->next)
        if (ngtcp2_cid_eq(&(*i)->id, id)) { struct name *n = *i; *i = n->next; free(n); return; }
}

static struct conn *conn_of(const struct quic *q, uint64_t token) {
    struct conn *c = token >= FIRST ? q->at[token % PLACES] : NULL;
    return c && c->token == token ? c : NULL;
}

static void drop(struct conn *c) {
    struct quic *q = c->of;
    for (int i = 0; i < 4096; i++)
        for (struct name **n = &q->names[i]; *n;) if ((*n)->c == c) { struct name *x = *n; *n = x->next; free(x); } else n = &(*n)->next;
    if (c->inbound && !c->up) q->half--;
    ngtcp2_conn_del(c->q);
    if (c->tls.ptls) { ngtcp2_crypto_picotls_deconfigure_session(&c->tls); ptls_free(c->tls.ptls); }
    for (struct piece *p = c->first; p;) { struct piece *n = p->next; free(p); p = n; }
    free(c->dg);
    free(c->kept);
    q->at[c->token % PLACES] = NULL;
    free(c);
}

/* What ngtcp2 calls. */

static ngtcp2_conn *conn_from(ngtcp2_crypto_conn_ref *r) { return ((struct conn *)r->user_data)->q; }
static void draw(uint8_t *b, size_t n, const ngtcp2_rand_ctx *x) { (void)x; if (RAND_bytes(b, (int)n) != 1) abort(); }
static int new_id(ngtcp2_conn *q, ngtcp2_cid *id, ngtcp2_stateless_reset_token *t, size_t n, void *u) {
    struct conn *c = u;
    (void)q;
    if (RAND_bytes(id->data, (int)n) != 1) return NGTCP2_ERR_CALLBACK_FAILURE;
    id->datalen = n;
    return ngtcp2_crypto_generate_stateless_reset_token(t->data, c->of->secret, 32, id) == 0 && call_it(c, id) == 0 ? 0 : NGTCP2_ERR_CALLBACK_FAILURE;
}
static int old_id(ngtcp2_conn *q, const ngtcp2_cid *id, void *u) { (void)q; forget_name(((struct conn *)u)->of, id); return 0; }

static int is_up(struct conn *c, int64_t stream) {
    uint8_t b[19];
    c->stream = stream;
    c->up = 1;
    if (c->inbound) c->of->half--;
    memcpy(b, &c->there.sin6_addr, 16);
    memcpy(b + 16, &c->there.sin6_port, 2);
    b[18] = (uint8_t)c->inbound;
    return put_record(c->of, c->token, UP, b, sizeof b);
}
static int opened(ngtcp2_conn *q, int64_t stream, void *u) {
    struct conn *c = u;
    (void)q;
    return c->inbound && !c->up && ngtcp2_is_bidi_stream(stream) && is_up(c, stream) != 0 ? NGTCP2_ERR_CALLBACK_FAILURE : 0;
}
static int came(ngtcp2_conn *q, uint32_t flags, int64_t stream, uint64_t at, const uint8_t *b, size_t n, void *u, void *su) {
    struct conn *c = u;
    (void)at; (void)su;
    if (stream != c->stream) return 0;
    if (n && put_record(c->of, c->token, STREAM, b, n) != 0) return NGTCP2_ERR_CALLBACK_FAILURE;
    /* The node takes all of it before more is read from the socket. */
    if (ngtcp2_conn_extend_max_stream_offset(q, stream, n) != 0) return NGTCP2_ERR_CALLBACK_FAILURE;
    ngtcp2_conn_extend_max_offset(q, n);
    if (flags & NGTCP2_STREAM_DATA_FLAG_FIN) c->dead = 1;
    return 0;
}
static int came_apart(ngtcp2_conn *q, uint32_t flags, const uint8_t *b, size_t n, void *u) {
    struct conn *c = u;
    (void)q; (void)flags;
    return c->up && n && put_record(c->of, c->token, DATAGRAM, b, n) != 0 ? NGTCP2_ERR_CALLBACK_FAILURE : 0;
}
static int got_there(ngtcp2_conn *q, int64_t stream, uint64_t at, uint64_t n, void *u, void *su) {
    struct conn *c = u;
    (void)q; (void)at; (void)su;
    if (stream != c->stream) return 0;
    c->held -= n;
    c->first_at += n;
    while (c->first && c->first_at >= c->first->len && c->first != c->next) {
        struct piece *p = c->first;
        c->first_at -= p->len;
        c->first = p->next;
        free(p);
    }
    return 0;
}
static int ended(ngtcp2_conn *q, uint32_t flags, int64_t stream, uint64_t rx, uint64_t tx, void *u, void *su) {
    (void)q; (void)flags; (void)rx; (void)tx; (void)su;
    if (stream == ((struct conn *)u)->stream) ((struct conn *)u)->dead = 1;
    return 0;
}
static int cut(ngtcp2_conn *q, int64_t stream, uint64_t size, uint64_t why, void *u, void *su) { (void)size; return ended(q, 0, stream, why, 0, u, su); }
static int more_room(ngtcp2_conn *q, int64_t stream, uint64_t most, void *u, void *su) {
    (void)q; (void)most; (void)su;
    if (stream == ((struct conn *)u)->stream) ((struct conn *)u)->blocked = 0;
    return 0;
}

static const ngtcp2_callbacks CALLS = {
    .client_initial = ngtcp2_crypto_client_initial_cb,
    .recv_client_initial = ngtcp2_crypto_recv_client_initial_cb,
    .recv_crypto_data = ngtcp2_crypto_recv_crypto_data_cb,
    .encrypt = ngtcp2_crypto_encrypt_cb,
    .decrypt = ngtcp2_crypto_decrypt_cb,
    .hp_mask = ngtcp2_crypto_hp_mask_cb,
    .recv_retry = ngtcp2_crypto_recv_retry_cb,
    .update_key = ngtcp2_crypto_update_key_cb,
    .delete_crypto_aead_ctx = ngtcp2_crypto_delete_crypto_aead_ctx_cb,
    .delete_crypto_cipher_ctx = ngtcp2_crypto_delete_crypto_cipher_ctx_cb,
    .version_negotiation = ngtcp2_crypto_version_negotiation_cb,
    .get_path_challenge_data2 = ngtcp2_crypto_get_path_challenge_data2_cb,
    .rand = draw,
    .get_new_connection_id2 = new_id,
    .remove_connection_id = old_id,
    .stream_open = opened,
    .recv_stream_data = came,
    .recv_datagram = came_apart,
    .acked_stream_data_offset = got_there,
    .stream_close2 = ended,
    .stream_reset = cut,
    .extend_max_stream_data = more_room,
};

/* Connections. */

static ngtcp2_path path_of(const addr6 *here, const addr6 *there) {
    return (ngtcp2_path){.local = {(ngtcp2_sockaddr *)here, sizeof *here}, .remote = {(ngtcp2_sockaddr *)there, sizeof *there}};
}

static void ways(ngtcp2_settings *s, ngtcp2_transport_params *p, ngtcp2_tstamp now) {
    /* First the largest that a line of 1500 bytes takes over IPv6 and over IPv4. */
    static const uint16_t sizes[] = {1452, 1472, 1420, 1372, 1280};
    ngtcp2_settings_default(s);
    s->initial_ts = now;
    s->cc_algo = NGTCP2_CC_ALGO_BBR;
    s->handshake_timeout = SHAKE_FOR;
    s->pmtud_probes = sizes;
    s->pmtud_probeslen = sizeof sizes / sizeof *sizes;
    s->max_tx_udp_payload_size = 1472;
    ngtcp2_transport_params_default(p);
    p->initial_max_stream_data_bidi_local = p->initial_max_stream_data_bidi_remote = WINDOW;
    p->initial_max_data = WINDOW + (WINDOW >> 1);
    p->initial_max_streams_uni = 0;
    p->max_idle_timeout = 15 * SEC;
    p->max_datagram_frame_size = 65535;
    /* The Rust program begins with packets of 1500 bytes, which no usual line takes, and needs long to find that out. So it is told. */
    p->max_udp_payload_size = 1452;
    p->active_connection_id_limit = 4;
}

static struct conn *new_conn(struct quic *q, int inbound, const addr6 *here, const addr6 *there, ngtcp2_tstamp now) {
    int i = 0;
    while (i < PLACES && q->at[i]) i++;
    struct conn *c = i < PLACES ? calloc(1, sizeof *c) : NULL;
    if (!c) return NULL;
    c->of = q;
    c->token = FIRST + ++q->uses * PLACES + (uint64_t)i;
    c->inbound = inbound;
    c->here = *here;
    c->there = *there;
    c->born = now;
    c->due = 0;
    c->stream = -1;
    c->dirty = 1;
    c->ref = (ngtcp2_crypto_conn_ref){.get_conn = conn_from, .user_data = c};
    c->more[0].type = c->more[1].type = UINT16_MAX;
    ngtcp2_crypto_picotls_ctx_init(&c->tls);
    c->tls.handshake_properties.additional_extensions = c->more;
    q->at[i] = c;
    if (i >= q->places) q->places = i + 1;
    if (inbound) q->half++;
    return c;
}

/* The TLS of a connection that ngtcp2 has made. */
static int dress(struct conn *c) {
    struct quic *q = c->of;
    c->tls.ptls = c->inbound ? ptls_server_new(&q->server) : ptls_client_new(&q->client);
    if (!c->tls.ptls) return -1;
    *ptls_get_data_ptr(c->tls.ptls) = &c->ref;
    if (c->inbound ? ngtcp2_crypto_picotls_configure_server_session(&c->tls) : ngtcp2_crypto_picotls_configure_client_session(&c->tls, c->q)) return -1;
    ngtcp2_conn_set_tls_native_handle(c->q, &c->tls);
    ngtcp2_conn_set_keep_alive_timeout(c->q, 5 * SEC);
    return c->inbound ? 0 : ptls_set_server_name(c->tls.ptls, "dummy.mycelium", 14);
}

/* Sends packets of the same size, but for the last, to one place. 1: the socket has no room now. */
static int send_batch(struct quic *q, const uint8_t *b, size_t n, size_t each, const addr6 *to, const addr6 *from) {
    union { struct cmsghdr h; uint8_t b[CMSG_SPACE(sizeof(struct in6_pktinfo)) + CMSG_SPACE(sizeof(uint16_t))]; } room;
    size_t at = 0;
    while (at < n) {
        size_t k = q->plain && n - at > each ? each : n - at, used = 0;
        struct iovec v = {.iov_base = (void *)(b + at), .iov_len = k};
        struct msghdr m = {.msg_name = (void *)to, .msg_namelen = sizeof *to, .msg_iov = &v, .msg_iovlen = 1, .msg_control = &room, .msg_controllen = sizeof room};
        memset(&room, 0, sizeof room);
        struct cmsghdr *h = CMSG_FIRSTHDR(&m);
        int known = !IN6_IS_ADDR_UNSPECIFIED(&from->sin6_addr);
#ifdef __APPLE__
        if (IN6_IS_ADDR_V4MAPPED(&from->sin6_addr)) known = 0;
#endif
        /* It answers from the address that was asked. */
        if (known) {
            struct in6_pktinfo i = {.ipi6_addr = from->sin6_addr, .ipi6_ifindex = IN6_IS_ADDR_LINKLOCAL(&from->sin6_addr) ? from->sin6_scope_id : 0};
            h->cmsg_level = IPPROTO_IPV6;
            h->cmsg_type = IPV6_PKTINFO;
            h->cmsg_len = CMSG_LEN(sizeof i);
            memcpy(CMSG_DATA(h), &i, sizeof i);
            used += CMSG_SPACE(sizeof i);
            h = (struct cmsghdr *)(room.b + used);
        }
#ifdef __linux__
        if (k > each) {
            uint16_t size = (uint16_t)each;
            h->cmsg_level = IPPROTO_UDP;
            h->cmsg_type = UDP_SEGMENT;
            h->cmsg_len = CMSG_LEN(sizeof size);
            memcpy(CMSG_DATA(h), &size, sizeof size);
            used += CMSG_SPACE(sizeof size);
        }
#endif
        m.msg_controllen = used;
        if (!used) m.msg_control = NULL;
        ssize_t r;
        do r = sendmsg(q->sock, &m, MSG_DONTWAIT); while (r < 0 && errno == EINTR);
        if (r < 0) {
            if (errno == EAGAIN || errno == ENOBUFS) return at == 0 ? 1 : 0; /* what is left of a batch is as good as lost */
            /* A network that cannot cut a batch up gets them one by one. */
            if (k > each && !q->plain && (errno == EIO || errno == EINVAL || errno == EOPNOTSUPP)) { q->plain = 1; continue; }
            if (k == n - at) return 0; /* like a packet that was lost on its way: one too large for the line, or a line that is down */
        }
        at += k;
    }
    return 0;
}

/* Sends a batch, or keeps it until there is room. */
static void send_out(struct conn *c, const uint8_t *b, size_t n, size_t each, const addr6 *to, const addr6 *from) {
    if (n == 0 || send_batch(c->of, b, n, each, to, from) == 0) return;
    if (!(c->kept = malloc(n))) return;
    memcpy(c->kept, b, n);
    c->kept_len = n;
    c->kept_each = each;
    c->kept_to = *to;
    c->kept_from = *from;
}

static size_t datagram_most(const struct conn *c) {
    const ngtcp2_transport_params *p = ngtcp2_conn_get_remote_transport_params2(c->q);
    size_t line = ngtcp2_conn_get_path_max_tx_udp_payload_size2(c->q), head = 1 + ngtcp2_conn_get_dcid2(c->q)->datalen + 4 + 16 + 3;
    if (!p || p->max_datagram_frame_size < 4 || line <= head) return 0;
    return line - head < p->max_datagram_frame_size - 3 ? line - head : (size_t)p->max_datagram_frame_size - 3;
}

/* One packet with what there is. Its length, 0 when none can go now, or an error of ngtcp2. */
static ngtcp2_ssize one_packet(struct conn *c, uint8_t *b, size_t room, ngtcp2_path_storage *ps, ngtcp2_tstamp now) {
    size_t most = datagram_most(c);
    int apart = c->up, stream = c->up;
    c->turn = !c->turn;
    for (;;) {
        ngtcp2_ssize r;
        int more = 0;
        while (c->dg_at < c->dg_end) {
            uint16_t n;
            memcpy(&n, c->dg + c->dg_at, 2);
            if (n <= most) break;
            c->dg_at += 2 + (size_t)n; /* the line became narrower since */
        }
        int has_apart = apart && c->dg_at < c->dg_end, has_stream = stream && c->unsent && !c->blocked;
        if (has_apart && (c->turn || !has_stream)) {
            uint16_t n;
            int taken = 0;
            memcpy(&n, c->dg + c->dg_at, 2);
            ngtcp2_vec v = {c->dg + c->dg_at + 2, n};
            r = ngtcp2_conn_writev_datagram(c->q, &ps->path, NULL, b, room, &taken, NGTCP2_WRITE_DATAGRAM_FLAG_MORE, 0, &v, 1, now);
            if (taken) c->dg_at += 2 + (size_t)n;
            more = r == NGTCP2_ERR_WRITE_MORE;
        } else if (has_stream) {
            ngtcp2_vec v[2];
            size_t k = 0, from = c->next_at;
            ngtcp2_ssize taken = -1;
            for (struct piece *p = c->next; p && k < 2; p = p->next, from = 0) if (p->len > from) v[k++] = (ngtcp2_vec){p->b + from, p->len - from};
            r = ngtcp2_conn_writev_stream(c->q, &ps->path, NULL, b, room, &taken, NGTCP2_WRITE_STREAM_FLAG_MORE, c->stream, v, k, now);
            if (taken > 0) {
                c->unsent -= (size_t)taken;
                c->next_at += (size_t)taken;
                while (c->next->next && c->next_at >= c->next->len) { c->next_at -= c->next->len; c->next = c->next->next; }
            }
            if (r == NGTCP2_ERR_STREAM_DATA_BLOCKED) { c->blocked = 1; continue; }
            if (r == NGTCP2_ERR_STREAM_NOT_FOUND || r == NGTCP2_ERR_STREAM_SHUT_WR) { stream = 0; c->dead = 1; continue; }
            more = r == NGTCP2_ERR_WRITE_MORE;
        } else {
            return ngtcp2_conn_writev_stream(c->q, &ps->path, NULL, b, room, NULL, 0, -1, NULL, 0, now);
        }
        if (!more) return r;
    }
}

/* Sends what this connection may send now. */
static void write_out(struct conn *c, ngtcp2_tstamp now) {
    struct quic *q = c->of;
    size_t n = 0, each = 0, all = 0, quantum = ngtcp2_conn_get_send_quantum2(c->q);
    addr6 to = c->there, from = c->here;
    c->dirty = 0;
    if (c->kept) {
        if (send_batch(q, c->kept, c->kept_len, c->kept_each, &c->kept_to, &c->kept_from) != 0) return;
        free(c->kept);
        c->kept = NULL;
    }
    while (!c->kept) {
        ngtcp2_path_storage ps;
        ngtcp2_path_storage_zero(&ps);
        size_t room = ngtcp2_conn_get_max_tx_udp_payload_size2(c->q);
        if (PACKET - n < room || (each && n / each >= 60)) { send_out(c, q->out, n, each, &to, &from); n = each = 0; continue; }
        ngtcp2_ssize r = one_packet(c, q->out + n, room, &ps, now);
        if (r < 0) { c->dead = 1; break; }
        if (r == 0) break;
        const addr6 *there = (const addr6 *)ps.path.remote.addr, *here = (const addr6 *)ps.path.local.addr;
        /* Only packets of one size to one place go together, but the last may be smaller. */
        if (n && ((size_t)r > each || memcmp(there, &to, sizeof to) != 0)) {
            send_out(c, q->out, n, each, &to, &from);
            memmove(q->out, q->out + n, (size_t)r);
            n = 0;
        }
        if (n == 0) { each = (size_t)r; to = *there; from = *here; }
        n += (size_t)r;
        all += (size_t)r;
        if ((size_t)r < each) { send_out(c, q->out, n, each, &to, &from); n = each = 0; }
        if (all >= quantum) break; /* the rest goes when its pace says so, and that is in its timer */
    }
    send_out(c, q->out, n, each, &to, &from);
    ngtcp2_conn_update_pkt_tx_time(c->q, now);
    if (c->dg_at == c->dg_end) c->dg_at = c->dg_end = 0;
}

/* Says goodbye, when there is somebody to say it to. */
static void say_bye(struct conn *c, int error) {
    uint8_t b[NGTCP2_MAX_UDP_PAYLOAD_SIZE];
    ngtcp2_path_storage ps;
    ngtcp2_ccerr why;
    ngtcp2_path_storage_zero(&ps);
    ngtcp2_ccerr_default(&why);
    if (error) ngtcp2_ccerr_set_liberr(&why, error, NULL, 0); else ngtcp2_ccerr_set_application_error(&why, 0, NULL, 0);
    if (ngtcp2_conn_in_draining_period2(c->q) || ngtcp2_conn_in_closing_period2(c->q)) return;
    ngtcp2_ssize r = ngtcp2_conn_write_connection_close(c->q, &ps.path, NULL, b, sizeof b, &why, now_ns());
    if (r > 0) (void)send_batch(c->of, b, (size_t)r, (size_t)r, (const addr6 *)ps.path.remote.addr, (const addr6 *)ps.path.local.addr);
}

/* One that is over: the node hears of it when it knew of it, or when it dialled it. */
static void over(struct conn *c) {
    if (c->up || !c->inbound) (void)put_record(c->of, c->token, GONE, NULL, 0);
    drop(c);
}

/* What comes. */

static void hand_in(struct conn *c, const addr6 *here, const addr6 *there, const uint8_t *b, size_t n, ngtcp2_tstamp now) {
    /* Who dialled knows no address of its own, so that it may change. */
    ngtcp2_path p = path_of(c->inbound ? here : &c->here, there);
    ngtcp2_pkt_info i = {0};
    int r = ngtcp2_conn_read_pkt(c->q, &p, &i, b, n, now);
    c->dirty = 1;
    if (r == 0 && !c->inbound && !c->up && ngtcp2_conn_get_handshake_completed2(c->q) && ngtcp2_conn_get_streams_bidi_left2(c->q)) {
        int64_t stream;
        r = ngtcp2_conn_open_bidi_stream(c->q, &stream, NULL);
        if (r == 0 && is_up(c, stream) != 0) r = NGTCP2_ERR_NOMEM;
    }
    if (r == NGTCP2_ERR_RETRY || r == NGTCP2_ERR_DROP_CONN || r == NGTCP2_ERR_DRAINING || r == NGTCP2_ERR_CLOSING) { over(c); return; }
    if (r != 0) { say_bye(c, r); over(c); return; }
    if (c->dead) { say_bye(c, 0); over(c); }
}

static void send_reset(struct quic *q, const ngtcp2_version_cid *v, const addr6 *here, const addr6 *there, size_t n, ngtcp2_tstamp now) {
    uint8_t b[64], noise[24];
    ngtcp2_cid id;
    ngtcp2_stateless_reset_token t;
    size_t k = n <= 43 ? n - NGTCP2_STATELESS_RESET_TOKENLEN - 1 : sizeof noise;
    if (now - q->reset_from > SEC) { q->reset_from = now; q->resets = 0; }
    if (n < 40 || k > sizeof noise || ++q->resets > RESETS || v->dcidlen != CID) return;
    ngtcp2_cid_init(&id, v->dcid, v->dcidlen);
    if (ngtcp2_crypto_generate_stateless_reset_token(t.data, q->secret, 32, &id) != 0 || RAND_bytes(noise, (int)k) != 1) return;
    ngtcp2_ssize r = ngtcp2_pkt_write_stateless_reset2(b, sizeof b, &t, noise, k);
    if (r > 0) (void)send_batch(q, b, (size_t)r, (size_t)r, there, here);
}

static void ask_back(struct quic *q, const ngtcp2_pkt_hd *hd, const addr6 *here, const addr6 *there, ngtcp2_tstamp now) {
    uint8_t b[NGTCP2_MAX_UDP_PAYLOAD_SIZE], t[NGTCP2_CRYPTO_MAX_RETRY_TOKENLEN2];
    ngtcp2_cid id = {.datalen = CID};
    if (RAND_bytes(id.data, CID) != 1) return;
    ngtcp2_ssize n = ngtcp2_crypto_generate_retry_token2(t, q->secret, 32, hd->version, (const ngtcp2_sockaddr *)there, sizeof *there, &id, &hd->dcid, now);
    if (n < 0) return;
    n = ngtcp2_crypto_write_retry(b, sizeof b, hd->version, &hd->scid, &id, &hd->dcid, t, (size_t)n);
    if (n > 0) (void)send_batch(q, b, (size_t)n, (size_t)n, there, here);
}

static void let_in(struct quic *q, const addr6 *here, const addr6 *there, const uint8_t *b, size_t n, ngtcp2_tstamp now) {
    ngtcp2_pkt_hd hd;
    ngtcp2_cid first, mine = {.datalen = CID};
    ngtcp2_settings s;
    ngtcp2_transport_params p;
    int asked = 0;
    if (ngtcp2_accept(&hd, b, n) != 0 || q->half >= HALF_MOST) return;
    if (hd.tokenlen && hd.token[0] == NGTCP2_CRYPTO_TOKEN_MAGIC_RETRY2) {
        if (ngtcp2_crypto_verify_retry_token2(&first, hd.token, hd.tokenlen, q->secret, 32, hd.version, (const ngtcp2_sockaddr *)there, sizeof *there, &hd.dcid, SHAKE_FOR, now) != 0) return;
        asked = 1;
    }
    if (!asked && q->half >= HALF_FREE) { ask_back(q, &hd, here, there, now); return; }
    struct conn *c = new_conn(q, 1, here, there, now);
    if (!c) return;
    ways(&s, &p, now);
    p.initial_max_streams_bidi = 1;
    p.original_dcid = asked ? first : hd.dcid;
    p.original_dcid_present = 1;
    if (asked) { p.retry_scid = hd.dcid; p.retry_scid_present = 1; s.token = hd.token; s.tokenlen = hd.tokenlen; s.token_type = NGTCP2_TOKEN_TYPE_RETRY; }
    p.stateless_reset_token_present = 1;
    ngtcp2_path w = path_of(&c->here, &c->there);
    if (RAND_bytes(mine.data, CID) != 1 || ngtcp2_crypto_generate_stateless_reset_token(p.stateless_reset_token, q->secret, 32, &mine) != 0
        || ngtcp2_conn_server_new(&c->q, &hd.scid, &mine, &w, hd.version, &CALLS, &s, &p, NULL, c) != 0
        || dress(c) != 0 || call_it(c, &mine) != 0 || call_it(c, &hd.dcid) != 0) { drop(c); return; }
    hand_in(c, here, there, b, n, now);
}

static void one_came(struct quic *q, const addr6 *here, const addr6 *there, const uint8_t *b, size_t n, ngtcp2_tstamp now) {
    ngtcp2_version_cid v;
    if (n < 21) return;
    int r = ngtcp2_pkt_decode_version_cid(&v, b, n, CID);
    if (r == NGTCP2_ERR_VERSION_NEGOTIATION) {
        uint8_t out[256];
        uint32_t ours[] = {NGTCP2_PROTO_VER_V1};
        ngtcp2_ssize k = n < NGTCP2_MAX_UDP_PAYLOAD_SIZE || v.scidlen > NGTCP2_MAX_CIDLEN || v.dcidlen > NGTCP2_MAX_CIDLEN ? 0
            : ngtcp2_pkt_write_version_negotiation(out, sizeof out, b[1], v.scid, v.scidlen, v.dcid, v.dcidlen, ours, 1);
        if (k > 0) (void)send_batch(q, out, (size_t)k, (size_t)k, there, here);
        return;
    }
    if (r != 0) return;
    struct conn *c = find(q, v.dcid, v.dcidlen);
    if (c) { hand_in(c, here, there, b, n, now); return; }
    if (b[0] & 0x80) { let_in(q, here, there, b, n, now); return; }
    /* Its other side may say so that it does not know this connection any more, and then has no name for it either. */
    for (int i = 0; i < q->places; i++)
        if (q->at[i] && memcmp(&q->at[i]->there.sin6_addr, &there->sin6_addr, 16) == 0 && q->at[i]->there.sin6_port == there->sin6_port) { hand_in(q->at[i], here, there, b, n, now); return; }
    send_reset(q, &v, here, there, n, now);
}

/* Reads the socket until it is empty, but not for ever. 1: there may be more. */
static int read_in(struct quic *q) {
    for (int round = 0; round < ROUNDS; round++) {
        addr6 from[BATCH];
        struct iovec v[BATCH];
        union { struct cmsghdr h; uint8_t b[CMSG_SPACE(sizeof(struct in6_pktinfo)) + CMSG_SPACE(sizeof(int))]; } room[BATCH];
#ifdef __linux__
        struct mmsghdr m[BATCH];
#else
        struct { struct msghdr msg_hdr; unsigned msg_len; } m[1];
#endif
        int most = (int)(sizeof m / sizeof *m), n;
        for (int i = 0; i < most; i++) {
            v[i] = (struct iovec){q->room[i], PACKET};
            memset(&m[i], 0, sizeof m[i]);
            m[i].msg_hdr = (struct msghdr){.msg_name = &from[i], .msg_namelen = sizeof from[i], .msg_iov = &v[i], .msg_iovlen = 1, .msg_control = &room[i], .msg_controllen = sizeof room[i]};
        }
#ifdef __linux__
        do n = recvmmsg(q->sock, m, BATCH, MSG_DONTWAIT, NULL); while (n < 0 && errno == EINTR);
#else
        ssize_t got;
        do got = recvmsg(q->sock, &m[0].msg_hdr, MSG_DONTWAIT); while (got < 0 && errno == EINTR);
        m[0].msg_len = got < 0 ? 0 : (unsigned)got;
        n = got < 0 ? -1 : 1;
#endif
        /* An error is that of a packet sent before, and stands for this one time. */
        if (n < 0) { if (errno == EAGAIN) return 0; continue; }
        ngtcp2_tstamp now = now_ns();
        for (int i = 0; i < n; i++) {
            addr6 here = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)q->port)}, there = from[i];
            size_t len = m[i].msg_len, each = len;
            there.sin6_flowinfo = 0;
            for (struct cmsghdr *h = CMSG_FIRSTHDR(&m[i].msg_hdr); h; h = CMSG_NXTHDR(&m[i].msg_hdr, h)) {
                if (h->cmsg_level == IPPROTO_IPV6 && h->cmsg_type == IPV6_PKTINFO) {
                    struct in6_pktinfo p;
                    memcpy(&p, CMSG_DATA(h), sizeof p);
                    here.sin6_addr = p.ipi6_addr;
                    if (IN6_IS_ADDR_LINKLOCAL(&p.ipi6_addr)) here.sin6_scope_id = (uint32_t)p.ipi6_ifindex;
                }
#ifdef __linux__
                int k;
                if (h->cmsg_level == IPPROTO_UDP && h->cmsg_type == UDP_GRO) { memcpy(&k, CMSG_DATA(h), sizeof k); if (k > 0) each = (size_t)k; }
#endif
            }
            for (size_t at = 0; at < len; at += each) one_came(q, &here, &there, q->room[i] + at, len - at < each ? len - at : each, now);
        }
    }
    return 1;
}

/* The timer of all connections. */
static void set_timer(struct quic *q, ngtcp2_tstamp now) {
    ngtcp2_tstamp at = q->soon ? now : UINT64_MAX;
    for (int i = 0; i < q->places; i++) if (q->at[i] && q->at[i]->due < at) at = q->at[i]->due;
    if (at == q->timer_at && !q->soon) return;
    q->timer_at = at;
#ifdef __linux__
    struct itimerspec t = {0};
    if (at != UINT64_MAX) { uint64_t left = at > now ? at - now : 1; t.it_value.tv_sec = (time_t)(left / SEC); t.it_value.tv_nsec = (long)(left % SEC); }
    timerfd_settime(q->timer, 0, &t, NULL);
#else
    struct kevent e;
    uint64_t left = at == UINT64_MAX ? 3600 * SEC : at > now ? at - now : 1;
    EV_SET(&e, 1, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_NSECONDS, (intptr_t)left, NULL);
    (void)kevent(q->poll, &e, 1, NULL, 0, NULL);
#endif
}

/* What the node calls. A handle is a pointer. */

static void tune(int fd) {
    int one = 1, zero = 0, room = 4 << 20;
    setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof zero);
    setsockopt(fd, IPPROTO_IPV6, IPV6_RECVPKTINFO, &one, sizeof one);
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &room, sizeof room);
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &room, sizeof room);
#ifdef __linux__
    int probe = IPV6_PMTUDISC_PROBE;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUFFORCE, &room, sizeof room); /* where it is allowed */
    setsockopt(fd, SOL_SOCKET, SO_SNDBUFFORCE, &room, sizeof room);
    setsockopt(fd, IPPROTO_UDP, UDP_GRO, &one, sizeof one);
    /* How large a packet may be is found out here, not by the system, and no packet is ever cut in pieces. */
    setsockopt(fd, IPPROTO_IPV6, IPV6_MTU_DISCOVER, &probe, sizeof probe);
    probe = IP_PMTUDISC_PROBE;
    setsockopt(fd, IPPROTO_IP, IP_MTU_DISCOVER, &probe, sizeof probe);
#else
    setsockopt(fd, IPPROTO_IPV6, IPV6_DONTFRAG, &one, sizeof one);
#endif
}

/* A certificate of its own, with the key of the node as its name, as the Rust program has it. */
static int certify(struct quic *q, const char *name) {
    char alt[160];
    EVP_PKEY *k = EVP_EC_gen("P-256");
    X509 *x = X509_new();
    X509_EXTENSION *e = NULL;
    int ok = 0;
    snprintf(alt, sizeof alt, "DNS:%s", name);
    if (k && x && X509_set_version(x, 2) && ASN1_INTEGER_set_uint64(X509_get_serialNumber(x), 1 + (now_ns() >> 1))
        && X509_gmtime_adj(X509_getm_notBefore(x), -86400) && X509_time_adj_ex(X509_getm_notAfter(x), 3650, 0, NULL)
        && X509_NAME_add_entry_by_txt(X509_get_subject_name(x), "CN", MBSTRING_ASC, (const uint8_t *)"mycelium", -1, -1, 0)
        && X509_set_issuer_name(x, X509_get_subject_name(x)) && X509_set_pubkey(x, k)
        && (e = X509V3_EXT_conf_nid(NULL, NULL, NID_subject_alt_name, alt)) && X509_add_ext(x, e, -1) && X509_sign(x, k, EVP_sha256()) > 0) {
        int n = i2d_X509(x, &q->cert.base);
        if (n > 0 && ptls_openssl_init_sign_certificate(&q->sign, k) == 0) { q->cert.len = (size_t)n; ok = 1; }
    }
    X509_EXTENSION_free(e);
    X509_free(x);
    EVP_PKEY_free(k);
    return ok ? 0 : -1;
}

void mycelium_quic_close(int64_t h) {
    struct quic *q = (struct quic *)(intptr_t)h;
    if (!q) return;
    for (int i = 0; i < q->places; i++) if (q->at[i]) { say_bye(q->at[i], 0); drop(q->at[i]); }
    if (q->sign.super.cb) ptls_openssl_dispose_sign_certificate(&q->sign);
    OPENSSL_free(q->cert.base);
    if (q->sock >= 0) close(q->sock);
    if (q->timer >= 0) close(q->timer);
    if (q->poll >= 0) close(q->poll);
    OPENSSL_cleanse(q->secret, 32);
    free(q->in);
    free(q);
}

/* Opens a port for QUIC. `seed`: the secret key of the node, from which comes a secret that stays the same after a new
 * start; `name`: its public key as text. Less than 0: an error. */
int64_t mycelium_quic_open(int32_t port, const uint8_t *seed, size_t seed_len, const uint8_t *name, size_t name_len) {
    static ptls_cipher_suite_t *ciphers[] = {
        &ptls_openssl_aes128gcmsha256, &ptls_openssl_aes256gcmsha384,
#if PTLS_OPENSSL_HAVE_CHACHA20_POLY1305
        &ptls_openssl_chacha20poly1305sha256,
#endif
        NULL};
    char text[130] = {0};
    addr6 at = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)port)};
    socklen_t n = sizeof at;
    if (seed_len != 32 || name_len >= sizeof text) return -EINVAL;
    memcpy(text, name, name_len);
    struct quic *q = calloc(1, sizeof *q);
    if (!q) return -ENOMEM;
    q->timer_at = UINT64_MAX;
    q->timer = -1;
    q->poll = new_poll();
    q->sock = new_socket(AF_INET6, SOCK_DGRAM);
#ifndef __linux__
    q->plain = 1; /* only Linux cuts a batch up: elsewhere it would go out as one packet that is far too large */
#endif
    int bad = q->poll < 0 || q->sock < 0 ? told(errno) : 0;
    if (!bad) { tune(q->sock); if (bind(q->sock, (struct sockaddr *)&at, sizeof at) != 0 || getsockname(q->sock, (struct sockaddr *)&at, &n) != 0) bad = told(errno); }
    q->port = ntohs(at.sin6_port);
#ifdef __linux__
    struct epoll_event e = {.events = EPOLLIN | EPOLLOUT | EPOLLET, .data.u32 = 0}, t = {.events = EPOLLIN, .data.u32 = 1};
    if (!bad && ((q->timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC)) < 0 || epoll_ctl(q->poll, EPOLL_CTL_ADD, q->sock, &e) != 0 || epoll_ctl(q->poll, EPOLL_CTL_ADD, q->timer, &t) != 0)) bad = errno;
#else
    struct kevent e[2];
    EV_SET(&e[0], q->sock, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
    EV_SET(&e[1], q->sock, EVFILT_WRITE, EV_ADD | EV_CLEAR, 0, 0, NULL);
    if (!bad && kevent(q->poll, e, 2, NULL, 0, NULL) != 0) bad = told(errno);
#endif
    unsigned len = 32;
    if (!bad && (!HMAC(EVP_sha256(), seed, 32, (const uint8_t *)"mycelium quic reset", 19, q->secret, &len) || RAND_bytes((uint8_t *)&q->salt, 8) != 1 || certify(q, text) != 0)) bad = EIO;
    q->server = (ptls_context_t){.random_bytes = ptls_openssl_random_bytes, .get_time = &ptls_get_time, .key_exchanges = ptls_openssl_key_exchanges, .cipher_suites = ciphers,
        .certificates = {.list = &q->cert, .count = 1}, .sign_certificate = &q->sign.super};
    q->client = (ptls_context_t){.random_bytes = ptls_openssl_random_bytes, .get_time = &ptls_get_time, .key_exchanges = ptls_openssl_key_exchanges, .cipher_suites = ciphers};
    if (!bad && (ngtcp2_crypto_picotls_configure_server_context(&q->server) != 0 || ngtcp2_crypto_picotls_configure_client_context(&q->client) != 0)) bad = EIO;
    if (bad) { mycelium_quic_close((int64_t)(intptr_t)q); return -bad; }
    return (int64_t)(intptr_t)q;
}

int32_t mycelium_quic_fd(int64_t h) { return ((struct quic *)(intptr_t)h)->poll; }
int32_t mycelium_quic_port(int64_t h) { return ((struct quic *)(intptr_t)h)->port; }

/* Dials. The number of the link, or less than 0. */
int64_t mycelium_quic_dial(int64_t h, const uint8_t *to, size_t to_len, int32_t port, uint32_t scope) {
    struct quic *q = (struct quic *)(intptr_t)h;
    addr6 there = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)port), .sin6_scope_id = scope}, here = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)q->port)};
    ngtcp2_cid other = {.datalen = 18}, mine = {.datalen = CID};
    ngtcp2_settings s;
    ngtcp2_transport_params p;
    ngtcp2_tstamp now = now_ns();
    if (to_len != 16) return -EINVAL;
    memcpy(&there.sin6_addr, to, 16);
    struct conn *c = new_conn(q, 0, &here, &there, now);
    if (!c) return -EMFILE;
    ways(&s, &p, now);
    p.initial_max_streams_bidi = 0;
    ngtcp2_path w = path_of(&c->here, &c->there);
    if (RAND_bytes(other.data, 18) != 1 || RAND_bytes(mine.data, CID) != 1
        || ngtcp2_conn_client_new(&c->q, &other, &mine, &w, NGTCP2_PROTO_VER_V1, &CALLS, &s, &p, NULL, c) != 0 || dress(c) != 0 || call_it(c, &mine) != 0) { drop(c); return -EIO; }
    return (int64_t)c->token;
}

/* Ends a link. */
void mycelium_quic_drop(int64_t h, uint64_t token) {
    struct conn *c = conn_of((struct quic *)(intptr_t)h, token);
    if (c) { say_bye(c, 0); drop(c); }
}

/* Gives a frame to a link. 1: it is taken, 0: not now, -1: there is no such link. With `data` it need not arrive. */
int32_t mycelium_quic_put(int64_t h, uint64_t token, int32_t data, const uint8_t *b, size_t n) {
    struct conn *c = conn_of((struct quic *)(intptr_t)h, token);
    if (!c || !c->up || c->dead) return -1;
    if (data && n <= datagram_most(c)) {
        uint16_t k = (uint16_t)n;
        if (c->dg_end - c->dg_at + n + 2 > DATAGRAMS) return 0;
        if (c->dg_room - c->dg_end < n + 2) {
            if (c->dg_at) { memmove(c->dg, c->dg + c->dg_at, c->dg_end - c->dg_at); c->dg_end -= c->dg_at; c->dg_at = 0; }
            if (c->dg_room - c->dg_end < n + 2) {
                size_t room = c->dg_room ? c->dg_room * 2 : 16384;
                uint8_t *p = realloc(c->dg, room);
                if (!p) return 0;
                c->dg = p;
                c->dg_room = room;
            }
        }
        memcpy(c->dg + c->dg_end, &k, 2);
        memcpy(c->dg + c->dg_end + 2, b, n);
        c->dg_end += n + 2;
    } else {
        if (c->unsent > STREAM_WAITS || c->held > STREAM_MOST) return 0;
        for (size_t at = 0; at < n;) {
            if (!c->last || c->last->len == PIECE) {
                struct piece *p = malloc(sizeof *p);
                if (!p) { c->dead = 1; return -1; }
                p->next = NULL;
                p->len = 0;
                if (c->last) c->last->next = p; else { c->first = c->next = p; c->first_at = c->next_at = 0; }
                c->last = p;
            }
            size_t k = PIECE - c->last->len < n - at ? PIECE - c->last->len : n - at;
            memcpy(c->last->b + c->last->len, b + at, k);
            c->last->len += k;
            at += k;
        }
        while (c->next->next && c->next_at >= c->next->len) { c->next_at -= c->next->len; c->next = c->next->next; }
        c->unsent += n;
        c->held += n;
    }
    c->dirty = 1;
    return 1;
}

/* Does what came and what is due. What the node has to know of it is for mycelium_quic_take. */
void mycelium_quic_work(int64_t h) {
    struct quic *q = (struct quic *)(intptr_t)h;
    int room = 0;
#ifdef __linux__
    struct epoll_event e[2];
    uint64_t x;
    int n = epoll_wait(q->poll, e, 2, 0);
    for (int i = 0; i < n; i++) if (e[i].data.u32 == 0 && (e[i].events & EPOLLOUT)) room = 1;
    if (read(q->timer, &x, 8) == 8) q->timer_at = UINT64_MAX;
#else
    struct kevent e[4];
    struct timespec t = {0};
    int n = kevent(q->poll, NULL, 0, e, 4, &t);
    for (int i = 0; i < n; i++) { if (e[i].filter == EVFILT_WRITE) room = 1; if (e[i].filter == EVFILT_TIMER) q->timer_at = UINT64_MAX; }
#endif
    int more = read_in(q);
    q->soon = more;
    ngtcp2_tstamp now = now_ns();
    for (int i = 0; i < q->places; i++) {
        struct conn *c = q->at[i];
        if (!c) continue;
        if (c->kept && room) c->dirty = 1;
        if (c->due > now) continue;
        c->dirty = 1;
        int r = ngtcp2_conn_handle_expiry(c->q, now);
        if (r == NGTCP2_ERR_IDLE_CLOSE) over(c);
        else if (r != 0) { say_bye(c, r); over(c); }
        else if (!c->up && now - c->born > SHAKE_FOR) { say_bye(c, 0); over(c); }
    }
}

/* Sends what may be sent, and sets the timer. To be called after anything was done. */
void mycelium_quic_flush(int64_t h) {
    struct quic *q = (struct quic *)(intptr_t)h;
    ngtcp2_tstamp now = now_ns();
    for (int i = 0; i < q->places; i++) {
        struct conn *c = q->at[i];
        if (!c || !c->dirty) continue;
        write_out(c, now);
        if (c->dead) { say_bye(c, 0); over(c); q->soon = 1; continue; }
        c->due = ngtcp2_conn_get_expiry2(c->q);
        if (!c->up && c->born + SHAKE_FOR + 1 < c->due) c->due = c->born + SHAKE_FOR + 1;
    }
    set_timer(q, now);
    q->soon = 0;
}

/* What came, as many whole things as there is room for: see put_record. How many bytes, 0 when there is nothing more. */
int64_t mycelium_quic_take(int64_t h, uint8_t *out, size_t len) {
    struct quic *q = (struct quic *)(intptr_t)h;
    size_t n = 0;
    while (q->in_at + n < q->in_end) {
        uint32_t k;
        memcpy(&k, q->in + q->in_at + n + 12, 4);
        if (n + 16 + k > len) break;
        n += 16 + k;
    }
    if (n) memcpy(out, q->in + q->in_at, n);
    q->in_at += n;
    /* What a burst needed is given back. */
    if (q->in_at == q->in_end && q->in_room > 4 << 20) { free(q->in); q->in = NULL; q->in_at = q->in_end = q->in_room = 0; }
    return (int64_t)n;
}
