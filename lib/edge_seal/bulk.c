/* Many packets with one call, by several threads. What can only be done one after the other, such as giving out numbers, was done before. See bulk.blood. */
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define TAG 16
#define HEAD 48
#define DATA_HEAD 16
#define PLACE 24
/* This many threads at most, with the one that asks. Measured with iperf3 on 16 cores: with two it was up to twice as fast as with one. Four gave
 * nothing more, and on a busy machine less: the one that asks waits for the slowest. */
#define THREADS 2
/* Fewer packets than this for each thread are not worth it. */
#define WORTH 12
#define CHUNK 4

/* A key for one direction. What OpenSSL needs for it is not for two threads at once, so each thread has its own, made when it is first needed. */
struct cipher { uint8_t key[32]; int seals; EVP_CIPHER_CTX *c[THREADS]; };
EVP_CIPHER_CTX *edge_context(int64_t h, int t) {
    struct cipher *k = (struct cipher *)(intptr_t)h;
    if (!k) return NULL;
    if (!k->c[t]) {
        EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
        if (c && EVP_CipherInit_ex(c, EVP_aes_256_gcm(), NULL, k->key, NULL, k->seals) != 1) { EVP_CIPHER_CTX_free(c); c = NULL; }
        k->c[t] = c;
    }
    return k->c[t];
}
/* 0 when it cannot be. */
int64_t edge_cipher(const uint8_t *key, size_t key_len, int32_t seals) {
    struct cipher *k = key_len == 32 ? OPENSSL_zalloc(sizeof *k) : NULL;
    if (!k) return 0;
    memcpy(k->key, key, 32); k->seals = seals ? 1 : 0;
    if (!edge_context((int64_t)(intptr_t)k, 0)) { OPENSSL_clear_free(k, sizeof *k); return 0; }
    return (int64_t)(intptr_t)k;
}
void edge_cipher_end(int64_t h) {
    struct cipher *k = (struct cipher *)(intptr_t)h;
    if (!k) return;
    for (int i = 0; i < THREADS; i++) EVP_CIPHER_CTX_free(k->c[i]);
    OPENSSL_clear_free(k, sizeof *k);
}

/* --- the cover of a packet: SipHash, as in fast_relay/relay.h, for bytes that stand anywhere. The tests compare them. */
#define ROTL(x, b) (((x) << (b)) | ((x) >> (64 - (b))))
#define ROUND do { v0 += v1; v1 = ROTL(v1, 13); v1 ^= v0; v0 = ROTL(v0, 32); v2 += v3; v3 = ROTL(v3, 16); v3 ^= v2; \
    v0 += v3; v3 = ROTL(v3, 21); v3 ^= v0; v2 += v1; v1 = ROTL(v1, 17); v1 ^= v2; v2 = ROTL(v2, 32); } while (0)
#define START(a, b) uint64_t v0 = (a) ^ 0x736f6d6570736575ull, v1 = (b) ^ 0x646f72616e646f6dull, v2 = (a) ^ 0x6c7967656e657261ull, v3 = (b) ^ 0x7465646279746573ull
#define WORD(m) do { uint64_t w_ = (m); v3 ^= w_; ROUND; ROUND; v0 ^= w_; } while (0)
static uint64_t tag_of(uint64_t a, uint64_t b, const uint64_t *w) {
    START(a, b);
    for (int i = 0; i < 10; i++) if (i != 5) WORD(w[i]);
    WORD((uint64_t)72 << 56); v2 ^= 0xff; ROUND; ROUND; ROUND; ROUND;
    return v0 ^ v1 ^ v2 ^ v3;
}
static void flip(uint64_t a, uint64_t b, uint64_t *w) {
    static const int at[3] = {1, 3, 6};
    for (int i = 0; i < 3; i++) {
        START(a, b); v1 ^= 0xee; WORD(w[5]); WORD((uint64_t)i); WORD(16ull << 56); v2 ^= 0xee; ROUND; ROUND; ROUND; ROUND;
        w[at[i]] ^= v0 ^ v1 ^ v2 ^ v3; v1 ^= 0xdd; ROUND; ROUND; ROUND; ROUND; w[at[i] + 1] ^= v0 ^ v1 ^ v2 ^ v3;
    }
}
/* 0: the cover is off. Else the packet is as it was. */
int32_t edge_uncover(uint64_t a, uint64_t b, uint8_t *m, size_t len) {
    uint64_t w[10];
    if (len < sizeof w || !(a | b)) return 1;
    memcpy(w, m, sizeof w); flip(a, b, w);
    if (tag_of(a, b, w) != w[5]) return 1;
    memcpy(m, w, sizeof w);
    return 0;
}

/* --- one packet */
struct seal { int64_t h; uint64_t n; uint32_t theirs, in, len, out; uint64_t a, b; uint8_t head[PLACE + HEAD]; };
struct open { int64_t h; uint64_t n; uint32_t in, len, out, zero; };
struct all { const uint8_t *jobs, *in; uint8_t *out, *good; };
static void put4(uint8_t *b, uint32_t x) { b[0] = (uint8_t)(x >> 24); b[1] = (uint8_t)(x >> 16); b[2] = (uint8_t)(x >> 8); b[3] = (uint8_t)x; }
static void put8(uint8_t *b, uint64_t x) { put4(b, (uint32_t)(x >> 32)); put4(b + 4, (uint32_t)x); }

static void seal_one(const struct all *w, size_t i, int t) {
    struct seal j; memcpy(&j, w->jobs + i * sizeof j, sizeof j);
    uint8_t *o = w->out + j.out, *p = o + PLACE, *d = p + HEAD, nonce[12] = {0}; uint32_t whole = HEAD + DATA_HEAD + j.len + TAG; int k = 0;
    EVP_CIPHER_CTX *c = edge_context(j.h, t);
    memcpy(o, j.head, sizeof j.head); o[0] = (uint8_t)(whole >> 8); o[1] = (uint8_t)whole;
    memset(d, 0, 4); d[0] = 3; put4(d + 4, j.theirs); put8(d + 8, j.n); put8(nonce + 4, j.n);
    w->good[i] = c && EVP_EncryptInit_ex(c, NULL, NULL, NULL, nonce) == 1 && EVP_EncryptUpdate(c, NULL, &k, p + 8, 32) == 1 && EVP_EncryptUpdate(c, NULL, &k, d, DATA_HEAD) == 1
        && EVP_EncryptUpdate(c, d + DATA_HEAD, &k, w->in + j.in, (int)j.len) == 1 && EVP_EncryptFinal_ex(c, d + DATA_HEAD + j.len, &k) == 1
        && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_GET_TAG, TAG, d + DATA_HEAD + j.len) == 1;
    /* Nothing of it leaves that is not sealed. */
    if (!w->good[i]) { memset(d, 0, DATA_HEAD + j.len + TAG); return; }
    if (j.a | j.b) { uint64_t x[10]; memcpy(x, p, sizeof x); x[5] = tag_of(j.a, j.b, x); flip(j.a, j.b, x); memcpy(p, x, sizeof x); }
}
static void open_one(const struct all *w, size_t i, int t) {
    struct open j; memcpy(&j, w->jobs + i * sizeof j, sizeof j);
    const uint8_t *p = w->in + j.in, *d = p + HEAD; uint8_t *o = w->out + j.out, nonce[12] = {0}; uint32_t len = j.len - HEAD - DATA_HEAD - TAG; int k = 0;
    EVP_CIPHER_CTX *c = edge_context(j.h, t);
    o[0] = (uint8_t)(len >> 8); o[1] = (uint8_t)len; put8(nonce + 4, j.n);
    w->good[i] = c && EVP_DecryptInit_ex(c, NULL, NULL, NULL, nonce) == 1 && EVP_DecryptUpdate(c, NULL, &k, p + 8, 32) == 1 && EVP_DecryptUpdate(c, NULL, &k, d, DATA_HEAD) == 1
        && (len == 0 || EVP_DecryptUpdate(c, o + 2, &k, d + DATA_HEAD, (int)len) == 1)
        && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_SET_TAG, TAG, (void *)(d + DATA_HEAD + len)) == 1 && EVP_DecryptFinal_ex(c, o + 2 + len, &k) == 1;
    if (!w->good[i]) OPENSSL_cleanse(o + 2, len);
}

/* --- the threads. They are made when there is much to do for the first time, look for work a little longer after some, and then sleep. */
typedef void (*one)(const struct all *, size_t, int);
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER, door = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t bell = PTHREAD_COND_INITIALIZER;
static atomic_uint turn, asleep, inside, is_open;
static atomic_size_t next_;
static one what; static const struct all *work_; static size_t many; static int threads;

static void do_some(int t) {
    for (;;) {
        size_t i = atomic_fetch_add(&next_, CHUNK);
        if (i >= many) return;
        for (size_t e = i + CHUNK < many ? i + CHUNK : many; i < e; i++) what(work_, i, t);
    }
}
static int64_t ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec; }
static void rest(void) {
#if defined(__x86_64__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ volatile("yield");
#endif
}
static void *helper(void *arg) {
    int t = (int)(intptr_t)arg; unsigned seen = 0;
    for (;;) {
        int64_t until = ns() + 50000;
        while (atomic_load(&turn) == seen && ns() < until) for (int i = 0; i < 32; i++) rest();
        if (atomic_load(&turn) == seen) {
            pthread_mutex_lock(&door); atomic_fetch_add(&asleep, 1);
            while (atomic_load(&turn) == seen) pthread_cond_wait(&bell, &door);
            atomic_fetch_sub(&asleep, 1); pthread_mutex_unlock(&door);
        }
        seen = atomic_load(&turn);
        /* Who comes late finds it closed. While somebody is inside, the one who asked waits. */
        atomic_fetch_add(&inside, 1);
        if (atomic_load(&is_open)) do_some(t);
        atomic_fetch_sub(&inside, 1);
    }
    return NULL;
}
static void begin_threads(void) {
    long cores = sysconf(_SC_NPROCESSORS_ONLN); int want = cores < THREADS ? (int)cores : THREADS; sigset_t all, was;
    threads = 1;
    /* A signal is for the threads of the app, which know what to do with it. */
    sigfillset(&all); pthread_sigmask(SIG_BLOCK, &all, &was);
    while (threads < want) { pthread_t p; if (pthread_create(&p, NULL, helper, (void *)(intptr_t)threads) != 0) break; pthread_detach(p); threads++; }
    pthread_sigmask(SIG_SETMASK, &was, NULL);
}
static void do_all(one f, const struct all *w, size_t n) {
    /* When another one has the threads, it is done here. The first place is for who asks: two never ask for the same keys. */
    if (n < 2 * WORTH || pthread_mutex_trylock(&gate) != 0) { for (size_t i = 0; i < n; i++) f(w, i, 0); return; }
    if (!threads) begin_threads();
    what = f; work_ = w; many = n; atomic_store(&next_, 0); atomic_store(&is_open, 1); atomic_fetch_add(&turn, 1);
    if (atomic_load(&asleep)) { pthread_mutex_lock(&door); for (size_t i = 1; i < n / WORTH && i < THREADS; i++) pthread_cond_signal(&bell); pthread_mutex_unlock(&door); }
    do_some(0);
    atomic_store(&is_open, 0); while (atomic_load(&inside)) rest();
    pthread_mutex_unlock(&gate);
}
/* How many were good, or -1 when a place is outside of what was given. `good` gets 1 or 0 for each. */
int32_t edge_seal_all(const uint8_t *jobs, size_t jobs_len, const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, uint8_t *good, size_t n) {
    struct all w = {jobs, in, out, good}; int32_t yes = 0;
    if (jobs_len != n * sizeof(struct seal)) return -1;
    for (size_t i = 0; i < n; i++) { struct seal j; memcpy(&j, jobs + i * sizeof j, sizeof j); if (j.len > 65000 || (size_t)j.in + j.len > in_len || (size_t)j.out + PLACE + HEAD + DATA_HEAD + j.len + TAG > out_len) return -1; }
    do_all(seal_one, &w, n);
    for (size_t i = 0; i < n; i++) yes += good[i];
    return yes;
}
int32_t edge_open_all(const uint8_t *jobs, size_t jobs_len, const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len, uint8_t *good, size_t n) {
    struct all w = {jobs, in, out, good}; int32_t yes = 0;
    if (jobs_len != n * sizeof(struct open)) return -1;
    for (size_t i = 0; i < n; i++) { struct open j; memcpy(&j, jobs + i * sizeof j, sizeof j); if (j.len < HEAD + DATA_HEAD + TAG || j.len > 65535 || (size_t)j.in + j.len > in_len || (size_t)j.out + 2 + j.len - HEAD - DATA_HEAD - TAG > out_len) return -1; }
    do_all(open_one, &w, n);
    for (size_t i = 0; i < n; i++) yes += good[i];
    return yes;
}
