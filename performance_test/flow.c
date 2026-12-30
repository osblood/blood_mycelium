/* Traffic between two machines, for run.py.
 *   flow serve                       takes everything below, on port 5201
 *   flow bulk ADDRESS SECS STREAMS   TCP, as fast as it goes: Mbit/s that the other side did receive
 *   flow turns ADDRESS SECS          64 bytes there and back, one after another: how many, and microseconds at 50, 90, 99 and 100%
 *   flow small ADDRESS SECS SIZE     UDP as fast as it goes: packets each second sent, and received there */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define PORT 5201
static struct sockaddr_in6 to = {.sin6_family = AF_INET6};
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void die(const char *w) { perror(w); exit(1); }
static int whole(int fd, void *b, size_t n) {
    for (size_t i = 0; i < n;) { ssize_t k = recv(fd, (char *)b + i, n - i, 0); if (k <= 0) return 0; i += (size_t)k; }
    return 1;
}
static int call(char kind) {
    int fd = socket(AF_INET6, SOCK_STREAM, 0), one = 1;
    if (connect(fd, (void *)&to, sizeof to)) die("connect");
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    if (send(fd, &kind, 1, 0) != 1) die("send");
    return fd;
}
static volatile uint64_t udp_seen;
static void *udp(void *x) { int fd = *(int *)x; char b[2048]; for (;;) if (recv(fd, b, sizeof b, 0) > 0) udp_seen++; return NULL; }
static void *guest(void *x) {
    static __thread char b[1 << 18];
    int fd = (int)(intptr_t)x, one = 1;
    char kind;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    if (whole(fd, &kind, 1)) {
        if (kind == 'b') { uint64_t n = 0; ssize_t k; while ((k = recv(fd, b, sizeof b, 0)) > 0) n += (uint64_t)k; send(fd, &n, 8, MSG_NOSIGNAL); }
        if (kind == 't') while (whole(fd, b, 64) && send(fd, b, 64, MSG_NOSIGNAL) == 64) { }
        if (kind == 'u') { uint64_t n = udp_seen; send(fd, &n, 8, MSG_NOSIGNAL); }
    }
    close(fd);
    return NULL;
}
static void serve(void) {
    struct sockaddr_in6 me = {.sin6_family = AF_INET6, .sin6_port = htons(PORT)};
    int ear = socket(AF_INET6, SOCK_STREAM, 0), u = socket(AF_INET6, SOCK_DGRAM, 0), one = 1, room = 8 << 20;
    pthread_t t;
    setsockopt(ear, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(u, SOL_SOCKET, SO_RCVBUF, &room, sizeof room);
    if (bind(ear, (void *)&me, sizeof me) || listen(ear, 64) || bind(u, (void *)&me, sizeof me)) die("bind");
    pthread_create(&t, NULL, udp, &u);
    for (;;) { int fd = accept(ear, NULL, NULL); if (fd >= 0 && pthread_create(&t, NULL, guest, (void *)(intptr_t)fd) == 0) pthread_detach(t); }
}
static double until;
static uint64_t took[64];
static void *stream(void *x) {
    static __thread char b[1 << 18];
    int fd = call('b');
    while (now() < until) if (send(fd, b, sizeof b, 0) <= 0) die("send");
    shutdown(fd, SHUT_WR);
    if (!whole(fd, x, 8)) die("no count");
    close(fd);
    return NULL;
}
static int less(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
static uint64_t seen(void) { uint64_t n; int fd = call('u'); if (!whole(fd, &n, 8)) die("no count"); close(fd); return n; }

int main(int n, char **a) {
    if (n == 2 && !strcmp(a[1], "serve")) serve();
    if (n < 4 || inet_pton(AF_INET6, a[2], &to.sin6_addr) != 1) return 2;
    to.sin6_port = htons(PORT);
    double from = now();
    until = from + atof(a[3]);
    if (!strcmp(a[1], "bulk") && n == 5) {
        int k = atoi(a[4]);
        pthread_t t[64];
        uint64_t all = 0;
        if (k < 1 || k > 64) return 2;
        for (int i = 0; i < k; i++) pthread_create(&t[i], NULL, stream, &took[i]);
        for (int i = 0; i < k; i++) { pthread_join(t[i], NULL); all += took[i]; }
        printf("%.0f\n", (double)all * 8 / (now() - from) / 1e6);
    } else if (!strcmp(a[1], "turns")) {
        static float us[4000000];
        size_t k = 0;
        char b[64] = {0};
        int fd = call('t');
        while (now() < until && k < 4000000) { double s = now(); if (send(fd, b, 64, 0) != 64 || !whole(fd, b, 64)) die("turn"); us[k++] = (float)((now() - s) * 1e6); }
        qsort(us, k, sizeof *us, less);
        printf("%zu %.0f %.0f %.0f %.0f\n", k, us[k / 2], us[k * 9 / 10], us[k * 99 / 100], us[k - 1]);
    } else if (!strcmp(a[1], "small") && n == 5) {
        char b[2048] = {0};
        size_t size = (size_t)atoi(a[4]);
        int fd = socket(AF_INET6, SOCK_DGRAM, 0);
        if (size < 1 || size > 1352 || connect(fd, (void *)&to, sizeof to)) return 2;
        uint64_t was = seen(), k = 0;
        while (now() < until) for (int i = 0; i < 64; i++) k += send(fd, b, size, 0) == (ssize_t)size;
        double d = now() - from;
        sleep(1);
        printf("%.0f %.0f\n", (double)k / d, (double)(seen() - was) / d);
    } else return 2;
    return 0;
}
