#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
OUT_DIR="${BENCH_LOG_DIR:-$HOME/lrc_logs/bench_$(date +%Y%m%d_%H%M%S)}"
WORK_DIR="${TMPDIR:-$OUT_DIR}"
BENCH_BIN="$WORK_DIR/lrc_bench_fast"
MT_BIN="$WORK_DIR/lrc_bench_mt"
ITERS="${BENCH_ITERS:-2000000}"
THREADS="${BENCH_THREADS:-$(nproc 2>/dev/null || echo 4)}"

mkdir -p "$OUT_DIR"

mapfile -t SRC_FILES < <(find "$REPO_DIR/src" -name '*.c' ! -name 'main.c' | sort)
if [ "${#SRC_FILES[@]}" -eq 0 ]; then
  echo "[ERR] No library .c files found under $REPO_DIR/src" >&2
  exit 1
fi

echo "[1/5] Building single-core release benchmark (-O3)..."
"$CC_BIN" -std=c11 -O3 -DNDEBUG -Wall -Wextra -Werror \
  -I"$REPO_DIR/include" \
  -x c - "${SRC_FILES[@]}" -o "$BENCH_BIN" <<'C_EOF'
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lrc.h"

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main(int argc, char **argv) {
    size_t iters = (argc > 1) ? (size_t)strtoull(argv[1], NULL, 10) : 2000000u;

    const char *req_raw =
        "POST /api/v1/tick?a=1&b=hello%20world HTTP/1.1\r\n"
        "Host: 127.0.0.1:8080\r\n"
        "User-Agent: cafe-bench/1.0\r\n"
        "Content-Length: 11\r\n"
        "Connection: close\r\n"
        "\r\n"
        "hello world";
    size_t req_len = strlen(req_raw);

    volatile size_t sink = 0;
    LrcRequest req;
    double t0 = now_sec();
    for (size_t i = 0; i < iters; i++) {
        if (lrc_parse_request(req_raw, req_len, &req) == 0) {
            sink += req.header_count + (size_t)req.body_len;
        }
    }
    double t1 = now_sec();
    double parse_dt = t1 - t0;

    LrcResponse res;
    memset(&res, 0, sizeof(res));
    res.status = 200;
    snprintf(res.content_type, sizeof(res.content_type), "application/json");
    res.body = "{\"ok\":true}";
    res.body_len = 11;

    char out[4096];
    double t2 = now_sec();
    for (size_t i = 0; i < iters; i++) {
        size_t n = lrc_build_http_response(&res, out, sizeof(out));
        sink += n;
    }
    double t3 = now_sec();
    double build_dt = t3 - t2;

    printf("iters=%zu sink=%zu\n", iters, (size_t)sink);
    printf("parse_req: total=%.4fs rate=%.0f req/s ns_per_op=%.2f\n",
           parse_dt, (double)iters / parse_dt, (parse_dt * 1e9) / (double)iters);
    printf("build_resp: total=%.4fs rate=%.0f resp/s ns_per_op=%.2f\n",
           build_dt, (double)iters / build_dt, (build_dt * 1e9) / (double)iters);
    return 0;
}
C_EOF

echo "[2/5] Building multi-threaded pthreads benchmark (-O3, threads=$THREADS)..."
"$CC_BIN" -std=c11 -O3 -DNDEBUG -pthread -Wall -Wextra -Werror \
  -I"$REPO_DIR/include" \
  -x c - "${SRC_FILES[@]}" -o "$MT_BIN" <<'C_EOF'
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lrc.h"

static const char *REQ_RAW =
    "POST /api/v1/tick?a=1&b=hello%20world HTTP/1.1\r\n"
    "Host: 127.0.0.1:8080\r\n"
    "User-Agent: cafe-bench/1.0\r\n"
    "Content-Length: 11\r\n"
    "Connection: close\r\n"
    "\r\n"
    "hello world";

typedef struct {
    size_t iters_per_thread;
    size_t req_len;
    size_t sink;
    int mode; /* 0 = parse_req, 1 = build_resp */
    LrcResponse res;
} WorkerArg;

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void *worker_fn(void *ptr) {
    WorkerArg *arg = (WorkerArg *)ptr;
    size_t local_sink = 0;

    if (arg->mode == 0) {
        LrcRequest req;
        for (size_t i = 0; i < arg->iters_per_thread; i++) {
            if (lrc_parse_request(REQ_RAW, arg->req_len, &req) == 0) {
                local_sink += req.header_count + (size_t)req.body_len;
            }
        }
    } else {
        char out[4096];
        for (size_t i = 0; i < arg->iters_per_thread; i++) {
            local_sink += lrc_build_http_response(&arg->res, out, sizeof(out));
        }
    }

    arg->sink = local_sink;
    return NULL;
}

static double run_phase(int mode, size_t nthreads, size_t iters_per_thread,
                        size_t req_len, const LrcResponse *res_tmpl, size_t *out_sink) {
    pthread_t *tids = calloc(nthreads, sizeof(*tids));
    WorkerArg *args = calloc(nthreads, sizeof(*args));
    if (!tids || !args) {
        perror("calloc");
        exit(1);
    }

    for (size_t t = 0; t < nthreads; t++) {
        args[t].iters_per_thread = iters_per_thread;
        args[t].req_len = req_len;
        args[t].sink = 0;
        args[t].mode = mode;
        if (res_tmpl) args[t].res = *res_tmpl;
    }

    double t0 = now_sec();
    for (size_t t = 0; t < nthreads; t++) {
        if (pthread_create(&tids[t], NULL, worker_fn, &args[t]) != 0) {
            perror("pthread_create");
            exit(1);
        }
    }
    size_t total_sink = 0;
    for (size_t t = 0; t < nthreads; t++) {
        pthread_join(tids[t], NULL);
        total_sink += args[t].sink;
    }
    double t1 = now_sec();

    free(args);
    free(tids);
    *out_sink = total_sink;
    return t1 - t0;
}

int main(int argc, char **argv) {
    size_t nthreads = (argc > 1) ? (size_t)strtoull(argv[1], NULL, 10) : 4u;
    size_t iters_per_thread = (argc > 2) ? (size_t)strtoull(argv[2], NULL, 10) : 500000u;
    if (nthreads == 0) nthreads = 1;

    size_t total_iters = nthreads * iters_per_thread;
    size_t req_len = strlen(REQ_RAW);

    LrcResponse res;
    memset(&res, 0, sizeof(res));
    res.status = 200;
    snprintf(res.content_type, sizeof(res.content_type), "application/json");
    res.body = "{\"ok\":true}";
    res.body_len = 11;

    size_t parse_sink = 0, build_sink = 0;
    double parse_dt = run_phase(0, nthreads, iters_per_thread, req_len, NULL, &parse_sink);
    double build_dt = run_phase(1, nthreads, iters_per_thread, req_len, &res, &build_sink);

    printf("threads=%zu iters_per_thread=%zu total_iters=%zu sink=%zu\n",
           nthreads, iters_per_thread, total_iters, parse_sink + build_sink);
    printf("mt_parse_req: total=%.4fs rate=%.0f req/s\n",
           parse_dt, (double)total_iters / parse_dt);
    printf("mt_build_resp: total=%.4fs rate=%.0f resp/s\n",
           build_dt, (double)total_iters / build_dt);
    return 0;
}
C_EOF

echo "[3/5] Running single-core throughput benchmark..."
"$BENCH_BIN" "$ITERS" | tee "$OUT_DIR/bench_fast.log"

echo "[4/5] Running multi-threaded throughput benchmark..."
MT_ITERS_PER_THREAD="${BENCH_MT_ITERS:-500000}"
"$MT_BIN" "$THREADS" "$MT_ITERS_PER_THREAD" | tee "$OUT_DIR/bench_mt.log"

echo "[5/5] Hardware context..."
nproc 2>/dev/null || true

rm -f "$BENCH_BIN" "$MT_BIN"
echo "[DONE] Logs: $OUT_DIR"
