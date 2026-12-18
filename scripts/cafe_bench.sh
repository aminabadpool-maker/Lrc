#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
OUT_DIR="${BENCH_LOG_DIR:-$HOME/lrc_logs/bench_$(date +%Y%m%d_%H%M%S)}"
WORK_DIR="${TMPDIR:-$OUT_DIR}"
BENCH_BIN="$WORK_DIR/lrc_bench_fast"
ITERS="${BENCH_ITERS:-2000000}"

mkdir -p "$OUT_DIR"

mapfile -t SRC_FILES < <(find "$REPO_DIR/src" -name '*.c' ! -name 'main.c' | sort)
if [ "${#SRC_FILES[@]}" -eq 0 ]; then
  echo "[ERR] No library .c files found under $REPO_DIR/src" >&2
  exit 1
fi

echo "[1/3] Building release benchmark (-O3, no sanitizer overhead)..."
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

echo "[2/3] Running single-core throughput benchmark..."
"$BENCH_BIN" "$ITERS" | tee "$OUT_DIR/bench_fast.log"

echo "[3/3] Checking CPU governor / core count context (if readable)..."
nproc 2>/dev/null || true
rm -f "$BENCH_BIN"
echo "[DONE] Logs: $OUT_DIR/bench_fast.log"
