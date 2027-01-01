/* Brings relay.bpf.c into the kernel and keeps its tables. Only Linux has this; elsewhere each call says that it cannot.
 * When the program ends, for whatever reason, the kernel takes all of it away again. See kernel.blood. */
#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <string.h>
#define NOT_HERE (-38)
#ifdef __linux__
#include "relay.h"
#include <linux/bpf.h>
#include <linux/if_link.h>
#include <net/if.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "relay_code.h"
#define TABLES (sizeof table_defs / sizeof table_defs[0])
#define LINKS 64
struct relay { int table[TABLES], conf, rows, more, near, places, supers, counts, prog, pass, link[LINKS], links, cpus; struct row *homes; struct conf c; u64 in_more; };

static long bpf(int c, union bpf_attr *a) { return syscall(SYS_bpf, c, a, sizeof *a); }
static int put(int map, const void *k, const void *v) { union bpf_attr a = {0}; a.map_fd = (u32)map; a.key = (uintptr_t)k; a.value = (uintptr_t)v; return bpf(BPF_MAP_UPDATE_ELEM, &a) ? -errno : 0; }
static int cut(int map, const void *k) { union bpf_attr a = {0}; a.map_fd = (u32)map; a.key = (uintptr_t)k; return bpf(BPF_MAP_DELETE_ELEM, &a) && errno != ENOENT ? -errno : 0; }
static int table(struct relay *r, const char *name) { for (size_t i = 0; i < TABLES; i++) if (!strcmp(table_defs[i].name, name)) return r->table[i]; return -1; }
static char why[65536];
static int load(struct relay *r, const u64 *code, size_t n, const void *places) {
    const struct { u32 at, table; } *p = places;
    u64 *own = malloc(n * 8);
    if (!own) return -ENOMEM;
    memcpy(own, code, n * 8);
    for (; p->at != 0xffffffffu; p++) {
        struct bpf_insn *i = (struct bpf_insn *)&own[p->at];
        i->src_reg = BPF_PSEUDO_MAP_FD; i->imm = r->table[p->table];
    }
    union bpf_attr a = {0};
    a.prog_type = BPF_PROG_TYPE_XDP; a.insns = (uintptr_t)own; a.insn_cnt = (u32)n; a.license = (uintptr_t)"GPL"; memcpy(a.prog_name, "hmycelium", 9);
    int fd = (int)bpf(BPF_PROG_LOAD, &a);
    if (fd < 0) { int e = errno; a.log_buf = (uintptr_t)why; a.log_size = sizeof why; a.log_level = 1; bpf(BPF_PROG_LOAD, &a); fd = -e; }
    free(own);
    return fd;
}
void relay_close(int64_t h) {
    struct relay *r = (struct relay *)(intptr_t)h;
    if (!r) return;
    for (int i = 0; i < r->links; i++) close(r->link[i]);
    for (size_t i = 0; i < TABLES; i++) if (r->table[i] > 0) close(r->table[i]);
    if (r->prog > 0) close(r->prog);
    if (r->pass > 0) close(r->pass);
    if (r->homes) munmap(r->homes, sizeof(struct row) * ROWS);
    free(r);
}
/* The number of it, or what went wrong as a negative number of Linux. */
int64_t relay_open(const uint8_t *key, size_t key_len, uint32_t me, int32_t port) {
    struct relay *r = calloc(1, sizeof *r);
    int bad = 0;
    if (!r || key_len != 16 || me >= SUPERS) { free(r); return -EINVAL; }
    for (size_t i = 0; i < TABLES && !bad; i++) {
        union bpf_attr a = {0};
        a.map_type = table_defs[i].type; a.key_size = table_defs[i].key; a.value_size = table_defs[i].value; a.max_entries = table_defs[i].entries; a.map_flags = table_defs[i].flags;
        strncpy(a.map_name, table_defs[i].name, BPF_OBJ_NAME_LEN - 1);
        if ((r->table[i] = (int)bpf(BPF_MAP_CREATE, &a)) < 0) bad = -errno;
    }
    r->conf = table(r, "conf"); r->rows = table(r, "rows"); r->more = table(r, "more"); r->near = table(r, "near"); r->places = table(r, "places"); r->supers = table(r, "supers"); r->counts = table(r, "counts");
    r->cpus = (int)sysconf(_SC_NPROCESSORS_CONF);
    if (!bad && (r->prog = load(r, code_relay, sizeof code_relay / 8, places_relay)) < 0) bad = r->prog;
    if (!bad && (r->pass = load(r, code_pass, sizeof code_pass / 8, places_pass)) < 0) bad = r->pass;
    if (!bad) {
        void *m = mmap(NULL, sizeof(struct row) * ROWS, PROT_READ | PROT_WRITE, MAP_SHARED, r->rows, 0);
        if (m == MAP_FAILED) bad = -errno; else r->homes = m;
    }
    if (!bad) {
        u32 zero = 0;
        r->c = (struct conf){.me = me, .port = __builtin_bswap16((u16)port), .on = 1};
        memcpy(&r->c.k, key, 16);
        bad = put(r->conf, &zero, &r->c);
    }
    if (bad) { relay_close((int64_t)(intptr_t)r); return bad; }
    return (int64_t)(intptr_t)r;
}
/* Puts it on a network interface: 1 in the driver, 2 more slowly after it, or what went wrong. */
int32_t relay_attach(int64_t h, const uint8_t *name, size_t len, int32_t only_pass) {
    struct relay *r = (struct relay *)(intptr_t)h;
    char n[IFNAMSIZ] = {0};
    if (!r || len == 0 || len >= sizeof n || r->links == LINKS) return -EINVAL;
    memcpy(n, name, len);
    u32 i = if_nametoindex(n);
    if (!i) return -errno;
    for (int mode = 1; mode <= 2; mode++) {
        union bpf_attr a = {0};
        a.link_create.prog_fd = (u32)(only_pass ? r->pass : r->prog); a.link_create.target_ifindex = i; a.link_create.attach_type = BPF_XDP;
        a.link_create.flags = mode == 1 ? XDP_FLAGS_DRV_MODE : XDP_FLAGS_SKB_MODE;
        int fd = (int)bpf(BPF_LINK_CREATE, &a);
        if (fd >= 0) { r->link[r->links++] = fd; return mode; }
        if (mode == 2 || errno == EBUSY || errno == EPERM) return -errno;
    }
    return -EINVAL;
}
static struct hop hop_of(const uint8_t *b) { struct hop h = {0}; memcpy(&h.ip, b, 4); memcpy(&h.port, b + 4, 2); memcpy(&h.in, b + 6, 16); memcpy(&h.out, b + 22, 16); return h; }
/* `hop`: 4 bytes of IPv4, 2 of the port, and the two keys. Without one it is taken away. */
int32_t relay_near(int64_t h, const uint8_t *who, size_t who_len, uint32_t place, const uint8_t *hop, size_t len) {
    struct relay *r = (struct relay *)(intptr_t)h;
    struct edge e = {0};
    struct who w;
    int bad;
    if (!r || who_len != 16 || place >= NEAR || (len != 38 && len != 0)) return -EINVAL;
    memcpy(&w, who, 16);
    if (!len) { bad = cut(r->near, &w); return put(r->places, &place, &e) ? -EINVAL : bad; }
    e.hop = hop_of(hop); e.who = w;
    bad = put(r->places, &place, &e);
    return bad ? bad : put(r->near, &w, &place);
}
int32_t relay_super(int64_t h, uint32_t n, int32_t over, int32_t links, const uint8_t *hop, size_t len) {
    struct relay *r = (struct relay *)(intptr_t)h;
    if (!r || n >= SUPERS || over >= (int32_t)SUPERS - 1 || links < 0 || (len != 38 && len != 0)) return -EINVAL;
    struct hop v = {0};
    if (len) v = hop_of(hop);
    v.over = over < 0 ? 0 : (u16)(over + 1); v.links = (u64)links;
    return put(r->supers, &n, &v);
}
/* `home` -1: it has none any more. The kernel reads while we write: a place gets its home first, and its name after that. */
int32_t relay_home(int64_t h, const uint8_t *who, size_t len, int32_t home) {
    struct relay *r = (struct relay *)(intptr_t)h;
    struct who w;
    if (!r || len != 16 || home >= SUPERS) return -EINVAL;
    memcpy(&w, who, 16);
    u64 p = place_of(&r->c.k, &w);
    struct row *at = &r->homes[p & (ROWS - 1)];
    int empty = -1;
    for (int k = 0; k < 6; k++) {
        if (at->edge[k] == p) { if (home < 0) __atomic_store_n(&at->edge[k], 0, __ATOMIC_RELEASE); else __atomic_store_n(&at->home[k], (u16)home, __ATOMIC_RELEASE); return 0; }
        if (!at->edge[k] && empty < 0) empty = k;
    }
    if (home >= 0 && empty >= 0) {
        __atomic_store_n(&at->home[empty], (u16)home, __ATOMIC_RELEASE);
        __atomic_store_n(&at->edge[empty], p, __ATOMIC_RELEASE);
        if (r->in_more) (void)cut(r->more, &p);
        return 0;
    }
    if (home < 0) return r->in_more ? cut(r->more, &p) : 0;
    u32 v = (u32)home;
    r->in_more++;
    return put(r->more, &p, &v);
}
int32_t relay_counts(int64_t h, uint8_t *out, size_t len) {
    struct relay *r = (struct relay *)(intptr_t)h;
    if (!r || len != COUNTS * 8) return -EINVAL;
    u64 *v = calloc((size_t)r->cpus, 8), sum[COUNTS] = {0};
    for (u32 i = 0; v && i < COUNTS; i++) {
        union bpf_attr a = {0};
        a.map_fd = (u32)r->counts; a.key = (uintptr_t)&i; a.value = (uintptr_t)v;
        if (bpf(BPF_MAP_LOOKUP_ELEM, &a) == 0) for (int c = 0; c < r->cpus; c++) sum[i] += v[c];
    }
    free(v);
    memcpy(out, sum, sizeof sum);
    return 0;
}
/* For tests: lets the kernel do its work on one packet, as if it came at interface `index`. What it says (1 drop, 2 pass, 3 back, 4 to another one), times
 * 65536, with the length of what is in `out`; with `repeat` above 1 the nanoseconds for one. */
int64_t relay_try(int64_t h, const uint8_t *in, size_t in_len, int32_t index, int32_t repeat, uint8_t *out, size_t out_len) {
    struct relay *r = (struct relay *)(intptr_t)h;
    struct xdp_md x = {.data_end = (u32)in_len, .ingress_ifindex = (u32)index};
    union bpf_attr a = {0};
    if (!r) return -EINVAL;
    a.test.prog_fd = (u32)r->prog; a.test.data_in = (uintptr_t)in; a.test.data_size_in = (u32)in_len; a.test.data_out = (uintptr_t)out; a.test.data_size_out = (u32)out_len;
    a.test.ctx_in = (uintptr_t)&x; a.test.ctx_size_in = sizeof x; a.test.repeat = (u32)repeat;
    if (bpf(BPF_PROG_TEST_RUN, &a)) return -errno;
    return repeat > 1 ? (int64_t)a.test.duration : (int64_t)a.test.retval << 16 | a.test.data_size_out;
}
#else
int64_t relay_open(const uint8_t *key, size_t key_len, uint32_t me, int32_t port) { (void)key; (void)key_len; (void)me; (void)port; return NOT_HERE; }
void relay_close(int64_t h) { (void)h; }
int32_t relay_attach(int64_t h, const uint8_t *name, size_t len, int32_t only_pass) { (void)h; (void)name; (void)len; (void)only_pass; return NOT_HERE; }
int32_t relay_near(int64_t h, const uint8_t *who, size_t who_len, uint32_t place, const uint8_t *hop, size_t len) { (void)h; (void)who; (void)who_len; (void)place; (void)hop; (void)len; return NOT_HERE; }
int32_t relay_super(int64_t h, uint32_t n, int32_t over, int32_t links, const uint8_t *hop, size_t len) { (void)h; (void)n; (void)over; (void)links; (void)hop; (void)len; return NOT_HERE; }
int32_t relay_home(int64_t h, const uint8_t *who, size_t len, int32_t home) { (void)h; (void)who; (void)len; (void)home; return NOT_HERE; }
int32_t relay_counts(int64_t h, uint8_t *out, size_t len) { (void)h; (void)out; (void)len; return NOT_HERE; }
int64_t relay_try(int64_t h, const uint8_t *in, size_t in_len, int32_t index, int32_t repeat, uint8_t *out, size_t out_len) { (void)h; (void)in; (void)in_len; (void)index; (void)repeat; (void)out; (void)out_len; return NOT_HERE; }
#endif
