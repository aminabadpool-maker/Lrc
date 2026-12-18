#!/usr/bin/env bash


set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
THREADS="${STRESS_THREADS:-8}"
ROUNDS_PER_THREAD="${STRESS_ROUNDS:-2000000}"
ST_ITERS="${STRESS_ST_ITERS:-6000000}"
OUT_DIR="${STRESS_LOG_DIR:-$HOME/lrc_logs/stress_max_$(date +%Y%m%d_%H%M%S)}"
WORK_DIR="${TMPDIR:-$OUT_DIR}"
BIN="$WORK_DIR/lrc_stress_max"
LEDGER="$HOME/lrc_logs/stress_max_history.tsv"

mkdir -p "$OUT_DIR" "$(dirname "$LEDGER")"

sample_thermal() {
  local label="$1"
  local ts
  ts="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  if command -v termux-battery-status >/dev/null 2>&1; then
    printf "[THERM] %s %s " "$label" "$ts"
    termux-battery-status 2>/dev/null | tr -d '\n' || true
    echo ""
  else
    local tz_val=""
    for p in /sys/class/thermal/thermal_zone*/temp; do
      if [ -r "$p" ]; then
        tz_val="$(cat "$p" 2>/dev/null || true)"
        break
      fi
    done
    tz10_val=$(cat /sys/class/thermal/thermal_zone10/temp 2>/dev/null || echo na)
    tz24_val=$(cat /sys/class/thermal/thermal_zone24/temp 2>/dev/null || echo na)
    echo "[THERM] ${label} ${ts} tz0_raw=${tz_val:-na} tz10_cpu13=${tz10_val:-na} tz24_cpumax=${tz24_val:-na}"
  fi
}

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
    int tid;
    uint64_t rounds;
    const char *req_ok;
    size_t req_ok_len;
    const char *req_clte;
    size_t req_clte_len;
    const char *req_huge_cl;
    size_t req_huge_cl_len;
    char *req_nul;
    size_t req_nul_len;
    char *req_cap_body;
    size_t req_cap_body_len;

    uint64_t ok_parse;
    uint64_t ok_reject;
    uint64_t ok_resp;
    uint64_t rej_resp;
    uint64_t checksum;
    double elapsed_sec;
} worker_t;

static void *stress_worker(void *arg) {
    worker_t *w = (worker_t *)arg;
    LrcRequest req;
    LrcResponse res_ok, res_bad;
    char out[16384];

    memset(&res_ok, 0, sizeof(res_ok));
    res_ok.status = 200;
    snprintf(res_ok.content_type, sizeof(res_ok.content_type), "application/json");
    res_ok.body = "{\"ok\":1}";
    res_ok.body_len = 7;

    memset(&res_bad, 0, sizeof(res_bad));
    res_bad.status = 400;
    snprintf(res_bad.content_type, sizeof(res_bad.content_type), "text/plain\r\nEvil: 1");
    res_bad.body = "bad";
    res_bad.body_len = 3;

    uint64_t p_ok = 0, p_rej = 0, r_ok = 0, r_rej = 0, csum = 0;
    double t0 = now_sec();

    for (uint64_t i = 0; i < w->rounds; i++) {
        /* 1. Valid request */
        if (lrc_parse_request(w->req_ok, w->req_ok_len, &req) == 0) {
            p_ok++;
            csum += req.body_len;
        }
        size_t n1 = lrc_build_http_response(&res_ok, out, sizeof(out));
        if (n1 > 0) { r_ok++; csum += (uint8_t)out[n1 - 1]; }

        /* 2. Boundary 8192-byte body */
        if (lrc_parse_request(w->req_cap_body, w->req_cap_body_len, &req) == 0) {
            p_ok++;
            csum += req.body_len;
        }

        /* 3. Mixed adversarial rejections every 4th iteration */
        if ((i & 3u) == 0u) {
            if (lrc_parse_request(w->req_clte, w->req_clte_len, &req) != 0) p_rej++;
            if (lrc_parse_request(w->req_huge_cl, w->req_huge_cl_len, &req) != 0) p_rej++;
            if (lrc_parse_request(w->req_nul, w->req_nul_len, &req) != 0) p_rej++;
            if (lrc_build_http_response(&res_bad, out, sizeof(out)) == 0) r_rej++;
        }
    }

    double t1 = now_sec();
    w->elapsed_sec = t1 - t0;
    w->ok_parse = p_ok;
    w->ok_reject = p_rej;
    w->ok_resp = r_ok;
    w->rej_resp = r_rej;
    w->checksum = csum;
    return NULL;
}

int main(int argc, char **argv) {
    int threads = (argc > 1) ? atoi(argv[1]) : 8;
    uint64_t rounds = (argc > 2) ? strtoull(argv[2], NULL, 10) : 2000000ULL;
    uint64_t st_rounds = (argc > 3) ? strtoull(argv[3], NULL, 10) : 6000000ULL;

    const char *req_ok =
        "POST /api/v1/tick HTTP/1.1\r\n"
        "Host: 127.0.0.1:8080\r\n"
        "Content-Length: 7\r\n"
        "\r\n"
        "{\"ok\":1}";

    const char *req_clte =
        "POST / HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 5\r\n"
        "Transfer-Encoding: chunked\r\n"
        "\r\n"
        "0\r\n\r\n";

    const char *req_huge_cl =
        "POST / HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 8193\r\n"
        "\r\n"
        "abc";

    const char *nul_prefix = "GET /a\0b HTTP/1.1\r\nHost: x\r\n\r\n";
    size_t nul_len = 33;
    char *req_nul = malloc(nul_len);
    memcpy(req_nul, nul_prefix, nul_len);

    const size_t cap_sz = 8192;
    char *body_8k = malloc(cap_sz);
    memset(body_8k, 'A', cap_sz);
    char hdr_8k[256];
    int hlen = snprintf(hdr_8k, sizeof(hdr_8k),
                        "POST /upload HTTP/1.1\r\nHost: x\r\nContent-Length: %zu\r\n\r\n",
                        cap_sz);
    size_t cap_total = (size_t)hlen + cap_sz;
    char *req_cap_body = malloc(cap_total);
    memcpy(req_cap_body, hdr_8k, (size_t)hlen);
    memcpy(req_cap_body + hlen, body_8k, cap_sz);

    /* Phase 1: Single-thread marathon */
    worker_t st = {
        .tid = -1, .rounds = st_rounds,
        .req_ok = req_ok, .req_ok_len = strlen(req_ok),
        .req_clte = req_clte, .req_clte_len = strlen(req_clte),
        .req_huge_cl = req_huge_cl, .req_huge_cl_len = strlen(req_huge_cl),
        .req_nul = req_nul, .req_nul_len = nul_len,
        .req_cap_body = req_cap_body, .req_cap_body_len = cap_total
    };
    stress_worker(&st);
    uint64_t st_ops = st.ok_parse + st.ok_reject + st.ok_resp + st.rej_resp;
    printf("[ST_MAX] rounds=%llu elapsed=%.4fs ops=%llu ops_per_s=%.0f csum=%llu\n",
           (unsigned long long)st_rounds, st.elapsed_sec,
           (unsigned long long)st_ops,
           (double)st_ops / (st.elapsed_sec > 0 ? st.elapsed_sec : 1e-9),
           (unsigned long long)st.checksum);

    /* Phase 2: Multi-thread saturation */
    pthread_t *tids = calloc((size_t)threads, sizeof(pthread_t));
    worker_t *ws = calloc((size_t)threads, sizeof(worker_t));

    double mt_t0 = now_sec();
    for (int i = 0; i < threads; i++) {
        ws[i] = (worker_t){
            .tid = i, .rounds = rounds,
            .req_ok = req_ok, .req_ok_len = strlen(req_ok),
            .req_clte = req_clte, .req_clte_len = strlen(req_clte),
            .req_huge_cl = req_huge_cl, .req_huge_cl_len = strlen(req_huge_cl),
            .req_nul = req_nul, .req_nul_len = nul_len,
            .req_cap_body = req_cap_body, .req_cap_body_len = cap_total
        };
        pthread_create(&tids[i], NULL, stress_worker, &ws[i]);
    }

    uint64_t tot_ops = 0, tot_csum = 0;
    double min_t = 1e30, max_t = 0.0;
    for (int i = 0; i < threads; i++) {
        pthread_join(tids[i], NULL);
        uint64_t w_ops = ws[i].ok_parse + ws[i].ok_reject + ws[i].ok_resp + ws[i].rej_resp;
        tot_ops += w_ops;
        tot_csum += ws[i].checksum;
        if (ws[i].elapsed_sec < min_t) min_t = ws[i].elapsed_sec;
        if (ws[i].elapsed_sec > max_t) max_t = ws[i].elapsed_sec;
        printf("  [T%d] elapsed=%.4fs ops=%llu parse_ok=%llu rej_ok=%llu\n",
               i, ws[i].elapsed_sec, (unsigned long long)w_ops,
               (unsigned long long)ws[i].ok_parse, (unsigned long long)ws[i].ok_reject);
    }
    double mt_wall = now_sec() - mt_t0;
    double skew_pct = (max_t > 0.0) ? ((max_t - min_t) / max_t) * 100.0 : 0.0;
    printf("[MT_MAX] threads=%d wall=%.4fs min_w=%.4fs max_w=%.4fs skew=%.2f%% ops=%llu ops_per_s=%.0f csum=%llu\n",
           threads, mt_wall, min_t, max_t, skew_pct,
           (unsigned long long)tot_ops,
           (double)tot_ops / (mt_wall > 0 ? mt_wall : 1e-9),
           (unsigned long long)tot_csum);

    free(req_nul);
    free(body_8k);
    free(req_cap_body);
    free(tids);
    free(ws);
    return 0;
}
C_EOF

LOG_FILE="$OUT_DIR/stress_max.log"
COMMIT_SHA="$(git -C "$REPO_DIR" rev-parse --short HEAD 2>/dev/null || echo unknown)"
TS="$(date -u +%Y-%m-%dT%H:%M:%SZ)"

{
  sample_thermal "BEFORE"
  "$BIN" "$THREADS" "$ROUNDS_PER_THREAD" "$ST_ITERS"
  sample_thermal "AFTER"
} | tee "$LOG_FILE"

ST_SEC="$(awk '/^\[ST_MAX\]/{for(i=1;i<=NF;i++) if($i~/^elapsed=/) {sub("elapsed=","",$i); sub("s$","",$i); print $i}}' "$LOG_FILE")"
ST_OPS="$(awk '/^\[ST_MAX\]/{for(i=1;i<=NF;i++) if($i~/^ops_per_s=/) {sub("ops_per_s=","",$i); print $i}}' "$LOG_FILE")"
MT_SEC="$(awk '/^\[MT_MAX\]/{for(i=1;i<=NF;i++) if($i~/^wall=/) {sub("wall=","",$i); sub("s$","",$i); print $i}}' "$LOG_FILE")"
MT_OPS="$(awk '/^\[MT_MAX\]/{for(i=1;i<=NF;i++) if($i~/^ops_per_s=/) {sub("ops_per_s=","",$i); print $i}}' "$LOG_FILE")"
MT_SKEW="$(awk '/^\[MT_MAX\]/{for(i=1;i<=NF;i++) if($i~/^skew=/) {sub("skew=","",$i); sub("%$","",$i); print $i}}' "$LOG_FILE")"

if [ ! -f "$LEDGER" ]; then
  printf "timestamp\tcommit\tthreads\trounds\tst_sec\tst_ops_s\tmt_wall\tmt_ops_s\tskew_pct\n" > "$LEDGER"
fi
printf "%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n" \
  "$TS" "$COMMIT_SHA" "$THREADS" "$ROUNDS_PER_THREAD" "$ST_SEC" "$ST_OPS" "$MT_SEC" "$MT_OPS" "$MT_SKEW" >> "$LEDGER"

echo "--- Stress History (last 3) ---"
tail -n 4 "$LEDGER"

rm -f "$BIN"
echo "[DONE] Saved: $LOG_FILE (ledger: $LEDGER)"
