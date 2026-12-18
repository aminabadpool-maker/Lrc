#define _POSIX_C_SOURCE 200809L
#include "lrc.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

extern size_t lrc_expected_body_len(const char *hdr, size_t hdr_len);
extern int lrc_should_keep_alive(const char *hdr, size_t hdr_len);

static uint64_t g_rng = 0x9e3779b97f4a7c15ULL;
static uint32_t rng_u32(void) {
    uint64_t x = g_rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng = x;
    return (uint32_t)((x * 0x2545f4914f6cdd1dULL) >> 32);
}

static void hunt_ctrl(const LrcRequest *req, LrcResponse *res, LrcArena *arena) {
    (void)req;
    (void)arena;
    lrc_json(res, 200, "{\"hunt\":\"ok\"}");
}

static int fuzz_parser_and_framing(uint32_t iters) {
    static const char *seeds[] = {
        "GET / HTTP/1.1\r\nHost: a\r\n\r\n",
        "POST /users/1 HTTP/1.1\r\nContent-Length: 999999999999999999\r\n\r\n",
        "GET /%2e%2e/etc/passwd HTTP/1.1\r\nConnection: close\r\n\r\n",
        "GET /a?x=1&x=2&&=3%ZZ HTTP/1.0\r\nConnection: keep-alive\r\n\r\n",
        "HEAD / HTTP/1.1\r\nTransfer-Encoding: chunked\r\nContent-Length: 5\r\n\r\n",
        "GET / HTTP/1.1\r\nConnection: keep-alive, close\r\n\r\n",
        "GET / HTTP/1.1\nHost: lf-only\n\n",
        "GET / HTTP/1.1\rHost: cr-only\r\r"
    };
    const size_t nseeds = sizeof(seeds) / sizeof(seeds[0]);
    char buf[512];
    int anomalies = 0;

    for (uint32_t i = 0; i < iters; i++) {
        size_t len;
        if (i < nseeds * 64) {
            const char *s = seeds[i % nseeds];
            len = strlen(s);
            memcpy(buf, s, len);
        } else {
            len = 1 + (rng_u32() % (sizeof(buf) - 1));
            for (size_t j = 0; j < len; j++) {
                uint32_t r = rng_u32() % 100;
                if (r < 55) buf[j] = (char)(32 + (rng_u32() % 95));
                else if (r < 75) buf[j] = (rng_u32() & 1) ? '\r' : '\n';
                else if (r < 90) buf[j] = '%';
                else buf[j] = (char)(rng_u32() & 0xff);
            }
        }

        LrcRequest req;
        memset(&req, 0, sizeof(req));
        (void)lrc_parse_request(buf, len, &req);

        size_t cl = lrc_expected_body_len(buf, len);
        int ka = lrc_should_keep_alive(buf, len);
        if (ka != 0 && ka != 1) {
            fprintf(stderr, "[BUG] non-boolean keep-alive=%d at iter=%u\n", ka, i);
            anomalies++;
        }
        /* Flag suspiciously huge body length claims on tiny headers */
        if (cl > (1u << 30)) {
            fprintf(stderr, "[SUSPECT] huge expected_body_len=%zu at iter=%u\n", cl, i);
            anomalies++;
        }

        LrcKV params[4];
        size_t pc = 0;
        (void)lrc_match_pattern("/users/{id}", req.path, params, &pc);
    }

    /* Explicit NULL/zero-length safety probe */
    (void)lrc_expected_body_len(NULL, 0);
    (void)lrc_should_keep_alive(NULL, 0);
    return anomalies;
}

static int fuzz_arena_and_dispatch(uint32_t iters) {
    uint8_t backing[4096];
    LrcApp app;
    lrc_init(&app, 18080);
    lrc_get(&app, "/users/{id}", hunt_ctrl);

    int anomalies = 0;
    for (uint32_t i = 0; i < iters; i++) {
        size_t cap = 1 + (rng_u32() % sizeof(backing));
        LrcArena arena = {.buf = backing, .cap = cap, .offset = 0, .alloc_count = 0};

        for (int k = 0; k < 16; k++) {
            size_t sz = (rng_u32() % 512);
            void *p = lrc_arena_alloc(&arena, sz);
            if (p != NULL && arena.offset > arena.cap) {
                fprintf(stderr, "[BUG] arena overflow offset=%zu cap=%zu\n", arena.offset, arena.cap);
                anomalies++;
            }
        }

        LrcRequest req;
        memset(&req, 0, sizeof(req));
        snprintf(req.method, sizeof(req.method), "%s", (i % 7 == 0) ? "DELETE" : "GET");
        if (i % 11 == 0) snprintf(req.path, sizeof(req.path), "/users/../secret");
        else if (i % 5 == 0) snprintf(req.path, sizeof(req.path), "/users/");
        else snprintf(req.path, sizeof(req.path), "/users/%u", rng_u32());

        LrcResponse res;
        memset(&res, 0, sizeof(res));
        res.status = 404;
        int st = lrc_dispatch(&app, &req, &res, &arena);

        char out[128];
        size_t built = lrc_build_http_response(&res, out, sizeof(out));
        if (st == 200 && built == 0) {
            /* May be expected if payload > 128; only flag if status itself corrupted */
            if (res.status < 100 || res.status > 599) {
                fprintf(stderr, "[BUG] invalid status=%d\n", res.status);
                anomalies++;
            }
        }
    }

    lrc_free(&app);
    return anomalies;
}

static int send_all(int fd, const char *buf, size_t len, int byte_at_a_time) {
    size_t sent = 0;
    while (sent < len) {
        size_t chunk = byte_at_a_time ? 1 : (len - sent);
        ssize_t n = send(fd, buf + sent, chunk, 0);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static int sock_torture(uint16_t port, int rounds) {
    const char *req = "GET /ping HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    size_t rlen = strlen(req);
    int anomalies = 0;

    for (int i = 0; i < rounds; i++) {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) { anomalies++; continue; }

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            close(fd);
            anomalies++;
            continue;
        }

        int mode = i % 3;
        if (mode == 0) {
            /* Partial write: send half, close write side -> tests EOF/truncation handling */
            (void)send(fd, req, rlen / 2, 0);
            shutdown(fd, SHUT_WR);
        } else if (mode == 1) {
            /* 1-byte fragmented send */
            if (send_all(fd, req, rlen, 1) != 0) anomalies++;
        } else {
            /* Pipelined double request */
            if (send_all(fd, req, rlen, 0) != 0 || send_all(fd, req, rlen, 0) != 0) anomalies++;
        }

        char rbuf[1024];
        ssize_t n = recv(fd, rbuf, sizeof(rbuf) - 1, 0);
        if (mode != 0 && n <= 0) {
            fprintf(stderr, "[BUG] empty/failed recv on mode=%d iter=%d errno=%d\n", mode, i, errno);
            anomalies++;
        }
        close(fd);
    }
    return anomalies;
}

int main(int argc, char **argv) {
    uint32_t fuzz_iters = 200000;
    if (argc > 1 && strcmp(argv[1], "--sock") == 0) {
        uint16_t port = (argc > 2) ? (uint16_t)atoi(argv[2]) : 18080;
        int rounds = (argc > 3) ? atoi(argv[3]) : 500;
        int bad = sock_torture(port, rounds);
        printf("HUNT_SOCK port=%u rounds=%d anomalies=%d\n", port, rounds, bad);
        return bad ? 1 : 0;
    }

    int bad = 0;
    bad += fuzz_parser_and_framing(fuzz_iters);
    bad += fuzz_arena_and_dispatch(fuzz_iters / 4);
    printf("HUNT_FUZZ iters=%u anomalies=%d\n", fuzz_iters, bad);
    return bad ? 1 : 0;
}
