# Links over QUIC: what is not ours

`../quic.c` is ours. What stands here is taken over unchanged, because the OpenSSL of our systems (3.0) has no QUIC:

| folder | what | version | license |
|---|---|---|---|
| `ngtcp2/` | the protocol QUIC, and how it uses a TLS library: https://github.com/ngtcp2/ngtcp2 | v1.27.1 (5fcdec94) | MIT, `ngtcp2/COPYING` |
| `picotls/` | TLS 1.3, with the ciphers of OpenSSL: https://github.com/h2o/picotls | 599baf2f, which ngtcp2 v1.27.1 names | MIT, at the top of each file |

Only the files that are used are here. Of ngtcp2: `lib/*.c`, `lib/*.h` without the tests, the public headers in `include/`,
`crypto/shared.[ch]`, and `crypto/picotls/picotls.c` as `crypto/crypto_picotls.c`, so that no two files have one name.
`version.h` is what their build makes of `version.h.in`. Of picotls: `picotls.c`, `openssl.c`, `hpke.c` and their headers.

For a newer version: take the same files of the new release, and the commit of picotls that its README names; write both in
the table; then `blood test -k QUIC` with `--asan` and `--ubsan`, and `python3 performance_test/run.py far 3 quic`, which also
links with the Rust program in both directions.
