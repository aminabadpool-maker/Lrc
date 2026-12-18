#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "lrc.h"

static volatile sig_atomic_t g_stop = 0;

static void on_alarm(int sig) {
    (void)sig;
    g_stop = 1;
}

static uint64_t xorshift64(uint64_t *state) {
    uint64_t x = *state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return *state = x;
}

static void check_boundary_invariants(void) {
    const char *h_zero = "POST / HTTP/1.1\r\nContent-Length: 0\r\n\r\n";
    const char *h_cap  = "POST / HTTP/1.1\r\nContent-Length: 8192\r\n\r\n";
    const char *h_huge = "POST / HTTP/1.1\r\nContent-Length: 18446744073709551615\r\n\r\n";

    if (lrc_expected_body_len(h_zero, strlen(h_zero)) != 0) {
        fprintf(stderr, "[FAIL] boundary 0 mismatch\n");
        abort();
    }
    if (lrc_expected_body_len(h_cap, strlen(h_cap)) != 8192u) {
        fprintf(stderr, "[FAIL] boundary 8192 mismatch\n");
        abort();
    }
    if (lrc_expected_body_len(h_huge, strlen(h_huge)) != 8192u) {
        fprintf(stderr, "[FAIL] boundary UINT64_MAX cap mismatch\n");
        abort();
    }
    printf("[OK] boundary invariants (0, 8192, UINT64_MAX -> 8192)\n");
}

static void run_giant_header_fuzz(size_t iters) {
    uint8_t *buf = malloc(65536);
    if (!buf) abort();

    const char *prefix =
        "POST /upload HTTP/1.1\r\nHost: 127.0.0.1\r\n"
        "Transfer-Encoding: chunked\r\nContent-Length: 99999999999999999999\r\n"
        "X-Pad: ";
    size_t plen = strlen(prefix);
    uint64_t rng = 0xdeadbeefcafebabeULL;
    size_t ok_parse = 0;

    for (size_t i = 0; i < iters; i++) {
        size_t total = plen + (size_t)(xorshift64(&rng) % 56000);
        if (total > 65530) total = 65530;
        memcpy(buf, prefix, plen);
        for (size_t k = plen; k < total; k++) {
            buf[k] = (uint8_t)('A' + (xorshift64(&rng) % 26));
        }
        memcpy(buf + total - 4, "\r\n\r\n", 4);

        for (int m = 0; m < 16; m++) {
            size_t pos = (size_t)(xorshift64(&rng) % total);
            unsigned mode = (unsigned)(xorshift64(&rng) % 5);
            if (mode == 0) buf[pos] = 0x00;
            else if (mode == 1) buf[pos] = '\r';
            else if (mode == 2) buf[pos] = '\n';
            else if (mode == 3) buf[pos] = ':';
            else buf[pos] = (uint8_t)(xorshift64(&rng) & 0xff);
        }
        buf[total] = '\0';

        LrcRequest req;
        memset(&req, 0, sizeof(req));
        if (lrc_parse_request((const char *)buf, total, &req) == 0) ok_parse++;

        size_t exp = lrc_expected_body_len((const char *)buf, total);
        if (exp > 8192u) {
            fprintf(stderr, "[FAIL] giant fuzz iter=%zu exp=%zu\n", i, exp);
            abort();
        }
    }
    free(buf);
    printf("[METRIC] giant_fuzz iters=%zu parsed_ok=%zu\n", iters, ok_parse);
}

typedef struct {
    int id;
    uint16_t port;
    int rounds;
    int ok;
    int resets;
    int conn_err;
    int timeouts;
} WorkerArgs;

static int dial(uint16_t port) {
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

static void *flood_worker(void *arg) {
    WorkerArgs *w = (WorkerArgs *)arg;
    uint64_t rng = 0x9e3779b97f4a7c15ULL ^ (uint64_t)(w->id * 1315423911u);
    const char *req =
        "POST /echo HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 8192\r\n\r\n0123456789abcdef";
    size_t rlen = strlen(req);

    for (int r = 0; r < w->rounds && !g_stop; r++) {
        int fd = dial(w->port);
        if (fd < 0) {
            w->conn_err++;
            continue;
        }

        if ((r + w->id) % 17 == 0) {
            /* Slowloris / trickle 1 byte then drop or RST */
            (void)send(fd, "GET", 3, 0);
            usleep(2000);
            struct linger lg = {.l_onoff = 1, .l_linger = 0};
            setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
            close(fd);
            w->resets++;
            continue;
        }

        size_t off = 0;
        while (off < rlen) {
            size_t step = 1 + (size_t)(xorshift64(&rng) % 13);
            if (off + step > rlen) step = rlen - off;
            ssize_t n = send(fd, req + off, step, 0);
            if (n <= 0) break;
            off += (size_t)n;
        }

        char rbuf[1024];
        ssize_t n = recv(fd, rbuf, sizeof(rbuf) - 1, 0);
        if (n > 0) w->ok++;
        else if (n == 0 || errno == ECONNRESET) w->resets++;
        else w->timeouts++;
        close(fd);
    }
    return NULL;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGALRM, on_alarm);
    alarm(45);

    check_boundary_invariants();
    run_giant_header_fuzz(200000);

    const uint16_t port = 18189;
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

    const int threads = 8;
    pthread_t th[8];
    WorkerArgs args[8];
    for (int i = 0; i < threads; i++) {
        args[i] = (WorkerArgs){.id = i, .port = port, .rounds = 1500};
        pthread_create(&th[i], NULL, flood_worker, &args[i]);
    }

    int total_ok = 0, total_rst = 0, total_err = 0, total_to = 0;
    for (int i = 0; i < threads; i++) {
        pthread_join(th[i], NULL);
        total_ok += args[i].ok;
        total_rst += args[i].resets;
        total_err += args[i].conn_err;
        total_to += args[i].timeouts;
    }

    kill(pid, SIGTERM);
    int status = 0;
    waitpid(pid, &status, 0);

    printf("[METRIC] threads=%d rounds_per_thread=1500 ok=%d resets=%d conn_err=%d timeouts=%d stop=%d child_status=%d\n",
           threads, total_ok, total_rst, total_err, total_to, (int)g_stop, status);
    return 0;
}
