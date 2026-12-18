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

static size_t count_http_responses(const char *buf, size_t len) {
    const char *needle = "HTTP/1.";
    size_t nlen = 7;
    size_t count = 0;
    if (len < nlen) return 0;
    for (size_t i = 0; i + nlen <= len; i++) {
        if (memcmp(buf + i, needle, nlen) == 0) {
            count++;
            i += nlen - 1;
        }
    }
    return count;
}

static void run_framing_and_fuzz(size_t iters) {
    const char *seeds[] = {
        "GET / HTTP/1.1\r\nHost: localhost\r\nConnection: keep-alive\r\n\r\n",
        "POST /echo HTTP/1.1\r\nHost: x\r\nContent-Length: 18446744073709551615\r\n\r\nAAAA",
        "POST /echo HTTP/1.1\r\nHost: x\r\nContent-Length: 999999999\r\n\r\n",
        "GET / HTTP/1.1\r\nHost: a\r\n\r\nGET /ping HTTP/1.1\r\nHost: a\r\n\r\n",
        "GET /%00/x HTTP/1.1\r\nHost: a\r\nContent-Length: 0\r\n\r\n"
    };
    const size_t nseeds = sizeof(seeds) / sizeof(seeds[0]);
    uint64_t rng = 0xd1b54a32d192ed03ULL;
    size_t parsed_ok = 0, capped_nonzero = 0, over_cap = 0;

    uint8_t buf[16384];
    for (size_t i = 0; i < iters; i++) {
        const char *s = seeds[i % nseeds];
        size_t slen = strlen(s);
        memcpy(buf, s, slen);
        buf[slen] = '\0';

        int muts = 1 + (int)(xorshift64(&rng) % 10);
        for (int m = 0; m < muts; m++) {
            size_t pos = (size_t)(xorshift64(&rng) % slen);
            unsigned mode = (unsigned)(xorshift64(&rng) % 6);
            if (mode == 0) buf[pos] = (uint8_t)(xorshift64(&rng) & 0xff);
            else if (mode == 1) buf[pos] = '\0';
            else if (mode == 2) buf[pos] = '0';
            else if (mode == 3) buf[pos] = '9';
            else if (mode == 4) buf[pos] = '\n';
            else buf[pos] = ':';
        }

        LrcRequest req;
        memset(&req, 0, sizeof(req));
        if (lrc_parse_request((const char *)buf, slen, &req) == 0) parsed_ok++;

        size_t exp = lrc_expected_body_len((const char *)buf, slen);
        if (exp > 8192) {
            fprintf(stderr, "[FAIL] iter=%zu expected_body_len=%zu exceeds 8192\n", i, exp);
            abort();
        }
        if (exp > 0) capped_nonzero++;
        if (exp > 8192) over_cap++;
    }
    printf("[METRIC] fuzz_iters=%zu parsed_ok=%zu capped_nonzero=%zu over_8192=%zu\n",
           iters, parsed_ok, capped_nonzero, over_cap);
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

static void run_boss_storm(int rounds) {
    signal(SIGPIPE, SIG_IGN);
    uint16_t port = 18182;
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
    uint64_t rng = 0x517cc1b727220a95ULL;
    int ok = 0, resets = 0, timeouts = 0, short_reads = 0;
    int pipe_sent = 0, pipe_single_resp = 0, pipe_multi_resp = 0;
    int short_body_sent = 0, short_body_resp = 0;
    size_t max_resp_bytes = 0;

    for (int r = 0; r < rounds; r++) {
        int fd = connect_loopback(port);
        if (fd < 0) { timeouts++; continue; }

        int is_pipe = (r % 19 == 0);
        int is_short_body = (!is_pipe && (r % 11 == 0));

        const char *payload;
        if (is_pipe) {
            payload = "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\nGET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
            pipe_sent++;
        } else if (is_short_body) {
            payload = "POST /echo HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 64\r\n\r\nhalf";
            short_body_sent++;
        } else {
            payload = "POST /echo HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 16\r\n\r\n0123456789abcdef";
        }
        size_t len = strlen(payload);

        size_t off = 0;
        while (off < len) {
            size_t chunk = 1 + (size_t)(xorshift64(&rng) % 5);
            if (off + chunk > len) chunk = len - off;
            ssize_t w = send(fd, payload + off, chunk, 0);
            if (w <= 0) break;
            off += (size_t)w;
        }

        if (r % 29 == 0) {
            struct linger lg = {.l_onoff = 1, .l_linger = 0};
            setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
            close(fd);
            resets++;
            continue;
        }

        char rbuf[4096];
        size_t total = 0;
        while (total < sizeof(rbuf) - 1) {
            ssize_t n = recv(fd, rbuf + total, sizeof(rbuf) - 1 - total, 0);
            if (n > 0) {
                total += (size_t)n;
            } else if (n == 0) {
                break;
            } else {
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                break;
            }
        }
        rbuf[total] = '\0';

        if (total > max_resp_bytes) max_resp_bytes = total;

        if (total > 0) {
            ok++;
            if (is_pipe) {
                size_t hits = count_http_responses(rbuf, total);
                if (hits >= 2) pipe_multi_resp++;
                else pipe_single_resp++;
            } else if (is_short_body) {
                short_body_resp++;
            }
        } else if (errno == ECONNRESET) {
            resets++;
        } else {
            short_reads++;
            if (errno == EAGAIN || errno == EWOULDBLOCK) timeouts++;
        }
        close(fd);
    }

    kill(pid, SIGTERM);
    int status = 0;
    waitpid(pid, &status, 0);
    printf("[METRIC] rounds=%d ok=%d resets=%d timeouts=%d short_reads=%d max_resp=%zu child_status=%d\n",
           rounds, ok, resets, timeouts, short_reads, max_resp_bytes, status);
    printf("[PIPE] sent=%d single_resp=%d multi_resp=%d short_body_sent=%d short_body_resp=%d\n",
           pipe_sent, pipe_single_resp, pipe_multi_resp, short_body_sent, short_body_resp);
}

int main(void) {
    run_framing_and_fuzz(1000000);
    run_boss_storm(3000);
    return 0;
}
