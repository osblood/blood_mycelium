/* The cryptography of OpenSSL, as the few calls that Noise and our signatures need. Each gives 0 when it worked. See keys.blood. */
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <stdint.h>
#include <string.h>

#define TAG 16

static int public_of(int kind, const uint8_t *seed, size_t seed_len, uint8_t *out, size_t out_len) {
    size_t n = 32;
    if (seed_len != 32 || out_len != 32) return 1;
    EVP_PKEY *k = EVP_PKEY_new_raw_private_key(kind, NULL, seed, 32);
    int ok = k && EVP_PKEY_get_raw_public_key(k, out, &n) == 1 && n == 32;
    EVP_PKEY_free(k);
    return ok ? 0 : 1;
}
int32_t edge_x_public(const uint8_t *seed, size_t a, uint8_t *out, size_t b) { return public_of(EVP_PKEY_X25519, seed, a, out, b); }
int32_t edge_sign_public(const uint8_t *seed, size_t a, uint8_t *out, size_t b) { return public_of(EVP_PKEY_ED25519, seed, a, out, b); }

/* Fails too when the other key is one of the few that give the same secret to everybody. */
int32_t edge_x_shared(const uint8_t *seed, size_t seed_len, const uint8_t *pub, size_t pub_len, uint8_t *out, size_t out_len) {
    static const uint8_t none[32];
    size_t n = 32;
    if (seed_len != 32 || pub_len != 32 || out_len != 32) return 1;
    EVP_PKEY *mine = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, seed, 32);
    EVP_PKEY *theirs = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, pub, 32);
    EVP_PKEY_CTX *c = mine ? EVP_PKEY_CTX_new(mine, NULL) : NULL;
    int ok = c && theirs && EVP_PKEY_derive_init(c) == 1 && EVP_PKEY_derive_set_peer(c, theirs) == 1 && EVP_PKEY_derive(c, out, &n) == 1 && n == 32
        && CRYPTO_memcmp(out, none, 32) != 0;
    EVP_PKEY_CTX_free(c);
    EVP_PKEY_free(mine);
    EVP_PKEY_free(theirs);
    return ok ? 0 : 1;
}

int32_t edge_sign(const uint8_t *seed, size_t seed_len, const uint8_t *text, size_t text_len, uint8_t *out, size_t out_len) {
    size_t n = 64;
    if (seed_len != 32 || out_len != 64) return 1;
    EVP_PKEY *k = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, seed, 32);
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    int ok = k && c && EVP_DigestSignInit(c, NULL, NULL, NULL, k) == 1 && EVP_DigestSign(c, out, &n, text, text_len) == 1 && n == 64;
    EVP_MD_CTX_free(c);
    EVP_PKEY_free(k);
    return ok ? 0 : 1;
}
int32_t edge_verify(const uint8_t *pub, size_t pub_len, const uint8_t *text, size_t text_len, const uint8_t *sig, size_t sig_len) {
    if (pub_len != 32 || sig_len != 64) return 1;
    EVP_PKEY *k = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, 32);
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    int ok = k && c && EVP_DigestVerifyInit(c, NULL, NULL, NULL, k) == 1 && EVP_DigestVerify(c, sig, 64, text, text_len) == 1;
    EVP_MD_CTX_free(c);
    EVP_PKEY_free(k);
    return ok ? 0 : 1;
}

int32_t edge_sha(const uint8_t *a, size_t a_len, const uint8_t *b, size_t b_len, uint8_t *out, size_t out_len) {
    unsigned n = 0;
    if (out_len != 32) return 1;
    EVP_MD_CTX *c = EVP_MD_CTX_new();
    int ok = c && EVP_DigestInit_ex(c, EVP_sha256(), NULL) == 1 && EVP_DigestUpdate(c, a, a_len) == 1 && EVP_DigestUpdate(c, b, b_len) == 1 && EVP_DigestFinal_ex(c, out, &n) == 1;
    EVP_MD_CTX_free(c);
    return ok ? 0 : 1;
}
int32_t edge_hmac(const uint8_t *key, size_t key_len, const uint8_t *text, size_t text_len, uint8_t *out, size_t out_len) {
    unsigned n = 0;
    return out_len == 32 && HMAC(EVP_sha256(), key, (int)key_len, text, text_len, out, &n) && n == 32 ? 0 : 1;
}

/* A key that stays set up, for one direction; 0 when it cannot be. Not for two threads at once. */
int64_t edge_cipher(const uint8_t *key, size_t key_len, int32_t seals) {
    EVP_CIPHER_CTX *c = key_len == 32 ? EVP_CIPHER_CTX_new() : NULL;
    if (c && EVP_CipherInit_ex(c, EVP_aes_256_gcm(), NULL, key, NULL, seals ? 1 : 0) != 1) { EVP_CIPHER_CTX_free(c); c = NULL; }
    return (int64_t)(intptr_t)c;
}
void edge_cipher_end(int64_t h) { EVP_CIPHER_CTX_free((EVP_CIPHER_CTX *)(intptr_t)h); }

/* The nonce of Noise for AES-GCM: four zeros, and the number with its high byte first. */
static void nonce_of(uint64_t n, uint8_t *out) {
    memset(out, 0, 4);
    for (int i = 0; i < 8; i++) out[4 + i] = (uint8_t)(n >> (56 - 8 * i));
}
/* `head` is not hidden, but may not change. `out` gets the text and its tag. */
int32_t edge_seal(int64_t h, uint64_t n, const uint8_t *head, size_t head_len, const uint8_t *text, size_t len, uint8_t *out, size_t out_len) {
    EVP_CIPHER_CTX *c = (EVP_CIPHER_CTX *)(intptr_t)h;
    uint8_t nonce[12];
    int k = 0;
    if (!c || len > 65535 || head_len > 65535 || out_len != len + TAG) return 1;
    nonce_of(n, nonce);
    return EVP_EncryptInit_ex(c, NULL, NULL, NULL, nonce) == 1 && (head_len == 0 || EVP_EncryptUpdate(c, NULL, &k, head, (int)head_len) == 1)
        && (len == 0 || EVP_EncryptUpdate(c, out, &k, text, (int)len) == 1) && EVP_EncryptFinal_ex(c, out + len, &k) == 1
        && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_GET_TAG, TAG, out + len) == 1 ? 0 : 1;
}
/* Nothing of a text that is not right is given away. */
int32_t edge_open(int64_t h, uint64_t n, const uint8_t *head, size_t head_len, const uint8_t *in, size_t in_len, uint8_t *out, size_t out_len) {
    EVP_CIPHER_CTX *c = (EVP_CIPHER_CTX *)(intptr_t)h;
    uint8_t nonce[12];
    int k = 0;
    if (!c || in_len < TAG || in_len > 65535 + TAG || head_len > 65535 || out_len != in_len - TAG) return 1;
    nonce_of(n, nonce);
    int ok = EVP_DecryptInit_ex(c, NULL, NULL, NULL, nonce) == 1 && (head_len == 0 || EVP_DecryptUpdate(c, NULL, &k, head, (int)head_len) == 1)
        && (out_len == 0 || EVP_DecryptUpdate(c, out, &k, in, (int)out_len) == 1)
        && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_SET_TAG, TAG, (void *)(in + out_len)) == 1 && EVP_DecryptFinal_ex(c, out + out_len, &k) == 1;
    if (!ok) OPENSSL_cleanse(out, out_len);
    return ok ? 0 : 1;
}

int32_t edge_random(uint8_t *out, size_t len) { return len <= 4096 && RAND_bytes(out, (int)len) == 1 ? 0 : 1; }
