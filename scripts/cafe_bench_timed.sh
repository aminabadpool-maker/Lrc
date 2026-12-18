#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
ITERS="${BENCH_ITERS:-2000000}"
THREADS="${BENCH_THREADS:-8}"
MT_ITERS="${BENCH_MT_ITERS:-500000}"
OUT_DIR="${BENCH_LOG_DIR:-$HOME/lrc_logs/bench_timed_$(date +%Y%m%d_%H%M%S)}"
WORK_DIR="${TMPDIR:-$OUT_DIR}"
BIN="$WORK_DIR/lrc_bench_timed"
LEDGER="$HOME/lrc_logs/bench_timing_history.tsv"

mkdir -p "$OUT_DIR" "$(dirname "$LEDGER")"

mapfile -t SRC_FILES < <(find "$REPO_DIR/src" -name '*.c' ! -name 'main.c' | sort)
[ "${#SRC_FILES[@]}" -gt 0 ] || { echo "[ERR] No library .c files" >&2; exit 1; }

"$CC_BIN" -std=c11 -O3 -DNDEBUG -pthread -Wall -Wextra -Werror \
  -I"$REPO_DIR/include" \
  -x c - "${SRC_FILES[@]}" -o "$BIN" <<'C_EOF'
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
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

typedef struct {
    const char *req_raw;
    size_t req_len;
    uint64_t iters;
    uint64_t ok_reqs;
    uint64_t ok_resps;
    double elapsed_sec;
} worker_arg_t;

static void *worker_fn(void *arg) {
    worker_arg_t *w = (worker_arg_t *)arg;
    LrcRequest req;
    LrcResponse res;
    char out[512];
    memset(&res, 0, sizeof(res));
    res.status = 200;
    snprintf(res.content_type, sizeof(res.content_type), "application/json");
    res.body = "{\"ok\":1}";
    res.body_len = 7;

    uint64_t ok_r = 0, ok_p = 0;
    double t0 = now_sec();
    for (uint64_t i = 0; i < w->iters; i++) {
        if (lrc_parse_request(w->req_raw, w->req_len, &req) == 0) ok_r++;
        size_t n = lrc_build_http_response(&res, out, sizeof(out));
        if (n > 0) ok_p++;
    }
    double t1 = now_sec();
    w->elapsed_sec = t1 - t0;
    w->ok_reqs = ok_r;
    w->ok_resps = ok_p;
    return NULL;
}

int main(int argc, char **argv) {
    uint64_t st_iters = (argc > 1) ? strtoull(argv[1], NULL, 10) : 2000000ULL;
    int threads = (argc > 2) ? atoi(argv[2]) : 8;
    uint64_t mt_iters = (argc > 3) ? strtoull(argv[3], NULL, 10) : 500000ULL;

    const char *raw =
        "POST /api/v1/tick HTTP/1.1\r\n"
        "Host: 127.0.0.1:8080\r\n"
        "Content-Length: 7\r\n"
        "\r\n"
        "{\"ok\":1}";
    size_t raw_len = strlen(raw);

    /* Single-thread timing */
    worker_arg_t st = { .req_raw = raw, .req_len = raw_len, .iters = st_iters };
    worker_fn(&st);
    double st_req_rps = (double)st.ok_reqs / (st.elapsed_sec > 0 ? st.elapsed_sec : 1e-9);
    double st_resp_rps = (double)st.ok_resps / (st.elapsed_sec > 0 ? st.elapsed_sec : 1e-9);

    printf("[ST] iters=%llu elapsed=%.4fs req_rps=%.0f resp_rps=%.0f\n",
           (unsigned long long)st_iters, st.elapsed_sec, st_req_rps, st_resp_rps);

    /* Multi-thread timing */
    pthread_t *tids = calloc((size_t)threads, sizeof(pthread_t));
    worker_arg_t *args = calloc((size_t)threads, sizeof(worker_arg_t));
    double mt_t0 = now_sec();
    for (int i = 0; i < threads; i++) {
        args[i].req_raw = raw;
        args[i].req_len = raw_len;
        args[i].iters = mt_iters;
        pthread_create(&tids[i], NULL, worker_fn, &args[i]);
    }
    uint64_t tot_ok_r = 0, tot_ok_p = 0;
    double max_t = 0.0;
    for (int i = 0; i < threads; i++) {
        pthread_join(tids[i], NULL);
        tot_ok_r += args[i].ok_reqs;
        tot_ok_p += args[i].ok_resps;
        if (args[i].elapsed_sec > max_t) max_t = args[i].elapsed_sec;
    }
    double mt_elapsed = now_sec() - mt_t0;
    double mt_req_rps = (double)tot_ok_r / (mt_elapsed > 0 ? mt_elapsed : 1e-9);
    double mt_resp_rps = (double)tot_ok_p / (mt_elapsed > 0 ? mt_elapsed : 1e-9);

    printf("[MT] threads=%d per_thread=%llu wall_elapsed=%.4fs max_worker=%.4fs req_rps=%.0f resp_rps=%.0f\n",
           threads, (unsigned long long)mt_iters, mt_elapsed, max_t, mt_req_rps, mt_resp_rps);

    free(tids);
    free(args);
    return 0;
}
C_EOF

COMMIT_SHA="$(git -C "$REPO_DIR" rev-parse --short HEAD 2>/dev/null || echo unknown)"
TS="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
RUN_LOG="$OUT_DIR/bench_timed.log"

"$BIN" "$ITERS" "$THREADS" "$MT_ITERS" | tee "$RUN_LOG"

ST_SEC="$(awk '/^\[ST\]/{for(i=1;i<=NF;i++) if($i~/^elapsed=/) {sub("elapsed=","",$i); sub("s$","",$i); print $i}}' "$RUN_LOG")"
ST_REQ="$(awk '/^\[ST\]/{for(i=1;i<=NF;i++) if($i~/^req_rps=/) {sub("req_rps=","",$i); print $i}}' "$RUN_LOG")"
MT_SEC="$(awk '/^\[MT\]/{for(i=1;i<=NF;i++) if($i~/^wall_elapsed=/) {sub("wall_elapsed=","",$i); sub("s$","",$i); print $i}}' "$RUN_LOG")"
MT_REQ="$(awk '/^\[MT\]/{for(i=1;i<=NF;i++) if($i~/^req_rps=/) {sub("req_rps=","",$i); print $i}}' "$RUN_LOG")"

if [ ! -f "$LEDGER" ]; then
  printf "timestamp\tcommit\tst_sec\tst_req_rps\tmt_sec\tmt_req_rps\n" > "$LEDGER"
fi
printf "%s\t%s\t%s\t%s\t%s\t%s\n" "$TS" "$COMMIT_SHA" "$ST_SEC" "$ST_REQ" "$MT_SEC" "$MT_REQ" >> "$LEDGER"

echo "--- Timing Delta vs Previous Run ---"
tail -n 3 "$LEDGER" | awk -F'\t' '
  NR==1 { next }
  NR==2 { prev_st=$3; prev_sr=$4; prev_mt=$5; prev_mr=$6; next }
  {
    d_st = ($3 - prev_st) / (prev_st > 0 ? prev_st : 1) * 100.0;
    d_sr = ($4 - prev_sr) / (prev_sr > 0 ? prev_sr : 1) * 100.0;
    d_mt = ($5 - prev_mt) / (prev_mt > 0 ? prev_mt : 1) * 100.0;
    d_mr = ($6 - prev_mr) / (prev_mr > 0 ? prev_mr : 1) * 100.0;
    printf "ST elapsed: %ss (%+.2f%%) | ST req/s: %s (%+.2f%%)\n", $3, d_st, $4, d_sr;
    printf "MT elapsed: %ss (%+.2f%%) | MT req/s: %s (%+.2f%%)\n", $5, d_mt, $6, d_mr;
  }
'
rm -f "$BIN"
echo "[DONE] Saved: $RUN_LOG (ledger: $LEDGER)"
