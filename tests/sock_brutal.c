#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef struct { uint16_t port; int reqs; int tid; uint64_t ok; uint64_t err; double *lat_ms; } WorkerArg;
static double now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec * 1e-6; }
static int cmp_dbl(const void *a, const void *b) { double da = *(const double *)a, db = *(const double *)b; return (da > db) - (da < db); }
static void *worker(void *p) {
    WorkerArg *w = (WorkerArg *)p;
    const char *payload = "GET /users/77?tab=feed HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    char buf[2048];
    for (int i = 0; i < w->reqs; i++) {
        double t0 = now_ms();
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) { w->err++; continue; }
        struct sockaddr_in addr; memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET; addr.sin_port = htons(w->port);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) { close(fd); w->err++; continue; }
        if (i % 250 == 249) { const char *bad = "BAD\r\n\r\n"; send(fd, bad, strlen(bad), 0); }
        else { send(fd, payload, strlen(payload), 0); }
        ssize_t n = recv(fd, buf, sizeof(buf) - 1, 0);
        close(fd);
        w->lat_ms[i] = now_ms() - t0;
        if (n > 12 && (strstr(buf, "200 OK") || strstr(buf, "400 Bad Request"))) w->ok++; else w->err++;
    }
    return NULL;
}
int main(int argc, char **argv) {
    uint16_t port = (argc > 1) ? (uint16_t)atoi(argv[1]) : 18080;
    int threads = (argc > 2) ? atoi(argv[2]) : 8;
    int per_t = (argc > 3) ? atoi(argv[3]) : 1500;
    int total = threads * per_t;
    double *all_lat = calloc((size_t)total, sizeof(double));
    pthread_t *ths = calloc((size_t)threads, sizeof(pthread_t));
    WorkerArg *args = calloc((size_t)threads, sizeof(WorkerArg));
    double t0 = now_ms();
    for (int t = 0; t < threads; t++) {
        args[t].port = port; args[t].reqs = per_t; args[t].tid = t; args[t].lat_ms = all_lat + (size_t)t * (size_t)per_t;
        pthread_create(&ths[t], NULL, worker, &args[t]);
    }
    uint64_t ok = 0, err = 0;
    for (int t = 0; t < threads; t++) { pthread_join(ths[t], NULL); ok += args[t].ok; err += args[t].err; }
    double dt_s = (now_ms() - t0) / 1e3;
    qsort(all_lat, (size_t)total, sizeof(double), cmp_dbl);
    double p50 = all_lat[total / 2], p99 = all_lat[(total * 99) / 100], mx = all_lat[total - 1];
    printf("BRUTAL_SOCK threads=%d total=%d dt=%.3fs rps=%.0f ok=%llu err=%llu p50=%.2fms p99=%.2fms max=%.2fms\n",
           threads, total, dt_s, dt_s > 0 ? total / dt_s : 0, (unsigned long long)ok, (unsigned long long)err, p50, p99, mx);
    free(all_lat); free(ths); free(args); return (err > 0) ? 1 : 0;
}
