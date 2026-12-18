#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "lrc.h"

static uint64_t xorshift64(uint64_t *state) {
    uint64_t x = *state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return *state = x;
}

static void mutate_payload(uint8_t *buf, size_t len, uint64_t *rng) {
    if (len == 0) return;
    int mutations = 1 + (int)(xorshift64(rng) % 8);
    for (int m = 0; m < mutations; m++) {
        size_t pos = (size_t)(xorshift64(rng) % len);
        unsigned mode = (unsigned)(xorshift64(rng) % 5);
        switch (mode) {
            case 0: buf[pos] = (uint8_t)(xorshift64(rng) & 0xff); break;
            case 1: buf[pos] = 0x00; break;
            case 2: buf[pos] = '\r'; if (pos + 1 < len) buf[pos + 1] = '\n'; break;
            case 3: buf[pos] = '9'; break;
            case 4: buf[pos] ^= 0x80; break;
        }
    }
}

static void run_parser_fuzz(size_t iters) {
    const char *seeds[] = {
        "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n",
        "POST /api HTTP/1.1\r\nHost: x\r\nContent-Length: 18446744073709551615\r\n\r\nbody",
        "POST /api HTTP/1.1\r\nHost: x\r\nContent-Length: -5\r\nConnection: keep-alive\r\n\r\n",
        "GET /%00/../../etc/passwd HTTP/1.1\r\nHost: a\r\n\r\n",
        "HEAD / HTTP/1.0\r\nContent-Length: 999999999999999999999\r\n\r\n"
    };
    const size_t nseeds = sizeof(seeds) / sizeof(seeds[0]);
    uint64_t rng = 0x9e3779b97f4a7c15ULL;

    uint8_t buf[16384];
    for (size_t i = 0; i < iters; i++) {
        const char *s = seeds[i % nseeds];
        size_t slen = strlen(s);
        if (slen > sizeof(buf) - 1) slen = sizeof(buf) - 1;
        memcpy(buf, s, slen);
        buf[slen] = '\0';

        mutate_payload(buf, slen, &rng);

        LrcRequest req;
        memset(&req, 0, sizeof(req));
        (void)lrc_parse_request((const char *)buf, slen, &req);
        (void)lrc_expected_body_len((const char *)buf, slen);
    }
    printf("[OK] parser_fuzz passed %zu iterations\n", iters);
}

static int connect_loopback(uint16_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void run_socket_storm(int rounds) {
    signal(SIGPIPE, SIG_IGN);
    uint16_t port = 18180;
    pid_t pid = fork();
    if (pid == 0) {
        LrcApp app;
        memset(&app, 0, sizeof(app));
        lrc_init(&app, port);
        (void)lrc_listen(&app);
        lrc_free(&app);
        _exit(0);
    }

    usleep(150000);
    uint64_t rng = 0x123456789abcdef0ULL;
    int resets = 0, timeouts = 0, ok = 0;

    for (int r = 0; r < rounds; r++) {
        int fd = connect_loopback(port);
        if (fd < 0) {
            timeouts++;
            continue;
        }

        const char *req = "POST /echo HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 16\r\n\r\n0123456789abcdef";
        size_t len = strlen(req);

        size_t off = 0;
        while (off < len) {
            size_t chunk = 1 + (size_t)(xorshift64(&rng) % 7);
            if (off + chunk > len) chunk = len - off;
            ssize_t w = send(fd, req + off, chunk, 0);
            if (w <= 0) break;
            off += (size_t)w;
        }

        if (r % 37 == 0) {
            struct linger lg = {.l_onoff = 1, .l_linger = 0};
            setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
            close(fd);
            resets++;
            continue;
        }

        char rbuf[512];
        ssize_t n = recv(fd, rbuf, sizeof(rbuf) - 1, 0);
        if (n > 0) ok++;
        else if (errno == ECONNRESET) resets++;
        else timeouts++;
        close(fd);
    }

    kill(pid, SIGTERM);
    int status = 0;
    waitpid(pid, &status, 0);
    printf("[OK] socket_storm rounds=%d ok=%d resets=%d timeouts=%d child_status=%d\n",
           rounds, ok, resets, timeouts, status);
}

int main(void) {
    run_parser_fuzz(500000);
    run_socket_storm(1000);
    return 0;
}
