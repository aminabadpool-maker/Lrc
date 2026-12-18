#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
THREADS="${BOSS_THREADS:-8}"
ROUNDS="${BOSS_ROUNDS:-2000000}"
PY_ROUNDS="${BOSS_PY_ROUNDS:-200000}"
OUT_DIR="${BOSS_LOG_DIR:-$HOME/lrc_logs/vs_python_$(date +%Y%m%d_%H%M%S)}"
WORK_DIR="${TMPDIR:-$OUT_DIR}"
C_BIN="$WORK_DIR/lrc_boss_telemetry"
PY_SCRIPT="$WORK_DIR/boss_ref.py"

mkdir -p "$OUT_DIR" "$WORK_DIR"

mapfile -t SRC_FILES < <(find "$REPO_DIR/src" -name '*.c' ! -name 'main.c' | sort)
[ "${#SRC_FILES[@]}" -gt 0 ] || { echo "[ERR] No library .c files" >&2; exit 1; }

"$CC_BIN" -std=c11 -O3 -DNDEBUG -pthread -Wall -Wextra -Werror \
  -I"$REPO_DIR/include" \
  -x c - "${SRC_FILES[@]}" -o "$C_BIN" <<'C_EOF'
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include "lrc.h"

static double now_mono(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void print_clock_utc(const char *tag) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm_utc;
    gmtime_r(&ts.tv_sec, &tm_utc);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
    printf("[%s] clock_utc=%s.%03ld\n", tag, buf, ts.tv_nsec / 1000000L);
}

static long read_rss_kb(void) {
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) return -1;
    char line[256];
    long rss = -1;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "VmRSS:", 6) == 0) {
            sscanf(line + 6, "%ld", &rss);
            break;
        }
    }
    fclose(f);
    return rss;
}

typedef struct {
    uint64_t rounds;
    const char *req_ok;
    size_t req_ok_len;
    const char *req_clte;
    size_t req_clte_len;
    const char *req_huge;
    size_t req_huge_len;
    const char *req_cap;
    size_t req_cap_len;
    uint64_t ops;
    uint64_t csum;
} w_arg_t;

static void *worker(void *arg) {
    w_arg_t *w = (w_arg_t *)arg;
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

    uint64_t ops = 0, csum = 0;
    for (uint64_t i = 0; i < w->rounds; i++) {
        if (lrc_parse_request(w->req_ok, w->req_ok_len, &req) == 0) { ops++; csum += req.body_len; }
        size_t n = lrc_build_http_response(&res_ok, out, sizeof(out));
        if (n > 0) { ops++; csum += (uint8_t)out[n - 1]; }
        if (lrc_parse_request(w->req_cap, w->req_cap_len, &req) == 0) { ops++; csum += req.body_len; }
        if ((i & 3u) == 0u) {
            if (lrc_parse_request(w->req_clte, w->req_clte_len, &req) != 0) ops++;
            if (lrc_parse_request(w->req_huge, w->req_huge_len, &req) != 0) ops++;
            if (lrc_build_http_response(&res_bad, out, sizeof(out)) == 0) ops++;
        }
    }
    w->ops = ops;
    w->csum = csum;
    return NULL;
}

int main(int argc, char **argv) {
    int threads = (argc > 1) ? atoi(argv[1]) : 8;
    uint64_t rounds = (argc > 2) ? strtoull(argv[2], NULL, 10) : 2000000ULL;

    const char *req_ok =
        "POST /api/v1/tick HTTP/1.1\r\nHost: 127.0.0.1:8080\r\nContent-Length: 7\r\n\r\n{\"ok\":1}";
    const char *req_clte =
        "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 5\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n";
    const char *req_huge =
        "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 8193\r\n\r\nabc";

    size_t cap_sz = 8192;
    char *body_8k = malloc(cap_sz);
    memset(body_8k, 'A', cap_sz);
    char hdr[256];
    int hlen = snprintf(hdr, sizeof(hdr),
                        "POST /upload HTTP/1.1\r\nHost: x\r\nContent-Length: %zu\r\n\r\n", cap_sz);
    size_t cap_total = (size_t)hlen + cap_sz;
    char *req_cap = malloc(cap_total);
    memcpy(req_cap, hdr, (size_t)hlen);
    memcpy(req_cap + hlen, body_8k, cap_sz);

    long rss_before = read_rss_kb();
    print_clock_utc("C_START");

    pthread_t *tids = calloc((size_t)threads, sizeof(pthread_t));
    w_arg_t *args = calloc((size_t)threads, sizeof(w_arg_t));

    double t0 = now_mono();
    for (int i = 0; i < threads; i++) {
        args[i] = (w_arg_t){
            .rounds = rounds,
            .req_ok = req_ok, .req_ok_len = strlen(req_ok),
            .req_clte = req_clte, .req_clte_len = strlen(req_clte),
            .req_huge = req_huge, .req_huge_len = strlen(req_huge),
            .req_cap = req_cap, .req_cap_len = cap_total
        };
        pthread_create(&tids[i], NULL, worker, &args[i]);
    }

    uint64_t tot_ops = 0, tot_csum = 0;
    for (int i = 0; i < threads; i++) {
        pthread_join(tids[i], NULL);
        tot_ops += args[i].ops;
        tot_csum += args[i].csum;
    }
    double wall = now_mono() - t0;

    struct rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    double cpu_user = (double)ru.ru_utime.tv_sec + (double)ru.ru_utime.tv_usec * 1e-6;
    double cpu_sys  = (double)ru.ru_stime.tv_sec + (double)ru.ru_stime.tv_usec * 1e-6;
    double cpu_tot  = cpu_user + cpu_sys;
    long rss_after  = read_rss_kb();

    print_clock_utc("C_END");
    printf("[C_LRC] threads=%d wall=%.4fs ops=%llu ops_per_s=%.0f cpu_user=%.4fs cpu_sys=%.4fs cpu_total=%.4fs cpu_util=%.1f%% rss_before_kb=%ld rss_after_kb=%ld maxrss_kb=%ld csum=%llu\n",
           threads, wall, (unsigned long long)tot_ops,
           (double)tot_ops / (wall > 0 ? wall : 1e-9),
           cpu_user, cpu_sys, cpu_tot,
           (wall > 0 ? (cpu_tot / wall) * 100.0 : 0.0),
           rss_before, rss_after, ru.ru_maxrss, (unsigned long long)tot_csum);

    free(body_8k);
    free(req_cap);
    free(tids);
    free(args);
    return 0;
}
C_EOF

cat <<'PY_EOF' > "$PY_SCRIPT"
import resource, sys, time

rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 200000
raw_ok = b"POST /api/v1/tick HTTP/1.1\r\nHost: 127.0.0.1:8080\r\nContent-Length: 7\r\n\r\n{\"ok\":1}"
raw_clte = b"POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 5\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n"
raw_cap = b"POST /upload HTTP/1.1\r\nHost: x\r\nContent-Length: 8192\r\n\r\n" + (b"A" * 8192)

t0 = time.monotonic()
ops = 0
csum = 0
for i in range(rounds):
    if b"\r\n\r\n" in raw_ok:
        _, body = raw_ok.split(b"\r\n\r\n", 1)
        ops += 1
        csum += len(body)
    resp = b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 7\r\nConnection: close\r\n\r\n{\"ok\":1}"
    ops += 1
    csum += resp[-1]
    if b"\r\n\r\n" in raw_cap:
        _, body = raw_cap.split(b"\r\n\r\n", 1)
        ops += 1
        csum += len(body)
    if (i & 3) == 0:
        if b"Content-Length:" in raw_clte and b"Transfer-Encoding:" in raw_clte:
            ops += 1

wall = time.monotonic() - t0
ru = resource.getrusage(resource.RUSAGE_SELF)
cpu_tot = ru.ru_utime + ru.ru_stime
print(
    f"[PY_REF] rounds={rounds} wall={wall:.4f}s ops={ops} "
    f"ops_per_s={ops/max(wall,1e-9):.0f} cpu_user={ru.ru_utime:.4f}s "
    f"cpu_sys={ru.ru_stime:.4f}s cpu_total={cpu_tot:.4f}s "
    f"cpu_util={(cpu_tot/max(wall,1e-9))*100:.1f}% maxrss_kb={ru.ru_maxrss} csum={csum}"
)
PY_EOF

LOG_FILE="$OUT_DIR/vs_python.log"
{
  "$C_BIN" "$THREADS" "$ROUNDS"

  if command -v python3 >/dev/null 2>&1; then
    PY_START="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "[PY_START] clock_utc=$PY_START"
    python3 "$PY_SCRIPT" "$PY_ROUNDS"
    echo "[PY_END] clock_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  else
    echo "[PY_REF] python3 not installed"
  fi
} | tee "$LOG_FILE"

rm -f "$C_BIN" "$PY_SCRIPT"
echo "[DONE] Saved: $LOG_FILE"
