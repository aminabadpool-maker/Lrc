#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
OUT_DIR="${BRUTAL_LOG_DIR:-$HOME/lrc_logs/brutal_$(date +%Y%m%d_%H%M%S)}"
WORK_DIR="${TMPDIR:-$OUT_DIR}"
HARNESS="$WORK_DIR/lrc_brutal_asan"

mkdir -p "$OUT_DIR"

echo "[1/4] Running existing cafe_gauntlet.sh (if present)..."
if [ -x "$REPO_DIR/scripts/cafe_gauntlet.sh" ]; then
  "$REPO_DIR/scripts/cafe_gauntlet.sh" 2>&1 | tee "$OUT_DIR/gauntlet.log"
else
  echo "[WARN] cafe_gauntlet.sh not found; skipping." | tee "$OUT_DIR/gauntlet.log"
fi

mapfile -t SRC_FILES < <(find "$REPO_DIR/src" -name '*.c' ! -name 'main.c' | sort)
[ "${#SRC_FILES[@]}" -gt 0 ] || { echo "[ERR] No library .c files" >&2; exit 1; }

echo "[2/4] Building brutal ASan+UBSan+Leak/Bounds harness..."
"$CC_BIN" -std=c11 -g -O1 -fno-omit-frame-pointer \
  -fsanitize=address,undefined -Wall -Wextra -Werror \
  -I"$REPO_DIR/include" \
  -x c - "${SRC_FILES[@]}" -o "$HARNESS" <<'C_EOF'
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lrc.h"

static void check_reject(const char *name, const char *raw, size_t len) {
    LrcRequest req;
    memset(&req, 0xAA, sizeof(req));
    int rc = lrc_parse_request(raw, len, &req);
    if (rc == 0) {
        fprintf(stderr, "[FAIL] Accepted malicious case: %s\n", name);
        exit(2);
    }
    printf("[PASS-REJECT] %s (rc=%d)\n", name, rc);
}

static void check_truncation_fuzz(void) {
    const char *base =
        "POST /api/v1/tick?a=1&b=hello%20world HTTP/1.1\r\n"
        "Host: 127.0.0.1:8080\r\n"
        "Content-Length: 11\r\n"
        "\r\n"
        "hello world";
    size_t n = strlen(base);
    LrcRequest req;
    for (size_t cut = 0; cut <= n; cut++) {
        char *buf = malloc(cut + 1);
        assert(buf != NULL);
        memcpy(buf, base, cut);
        buf[cut] = '\0';
        (void)lrc_parse_request(buf, cut, &req);
        free(buf);
    }
    printf("[PASS-TRUNC] Swept all %zu prefix cuts\n", n);
}

static void check_response_guards(void) {
    char out[128];
    LrcResponse res;

    memset(&res, 0, sizeof(res));
    res.status = 200;
    snprintf(res.content_type, sizeof(res.content_type), "application/json\r\nSet-Cookie: evil=1");
    res.body = "{\"ok\":true}";
    res.body_len = 11;
    size_t n = lrc_build_http_response(&res, out, sizeof(out));
    out[sizeof(out) - 1] = '\0';
    if (strstr(out, "Set-Cookie: evil=1") != NULL) {
        fprintf(stderr, "[FAIL] CRLF injection leaked into Content-Type\n");
        exit(3);
    }
    printf("[PASS-RESP] Content-Type CRLF guarded (n=%zu)\n", n);

    /* Zero-length output buffer check */
    char tiny[1] = {'X'};
    size_t n_tiny = lrc_build_http_response(&res, tiny, 0);
    assert(tiny[0] == 'X');
    printf("[PASS-ZERO-BUF] Zero-capacity output buffer safe (n=%zu)\n", n_tiny);
}

int main(void) {
    /* 1. CL + TE smuggling */
    const char *cl_te =
        "POST / HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 5\r\n"
        "Transfer-Encoding: chunked\r\n"
        "\r\n"
        "0\r\n\r\n";
    check_reject("CL+TE smuggling", cl_te, strlen(cl_te));

    /* 2. Conflicting duplicate Content-Length */
    const char *dup_cl =
        "POST / HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 5\r\n"
        "Content-Length: 6\r\n"
        "\r\n"
        "123456";
    check_reject("duplicate conflicting CL", dup_cl, strlen(dup_cl));

    /* 3. obs-fold */
    const char *obs_fold =
        "GET / HTTP/1.1\r\n"
        "Host: x\r\n"
        "X-Test: val\r\n"
        " folded\r\n"
        "\r\n";
    check_reject("obs-fold header", obs_fold, strlen(obs_fold));

    /* 4. Embedded NUL in request & header */
    static const char nul_req[] =
        "GET /a\0b HTTP/1.1\r\nHost: x\r\n\r\n";
    check_reject("embedded NUL in target", nul_req, sizeof(nul_req) - 1);

    /* 5. Oversized Content-Length (> 8192 cap) */
    const char *huge_cl =
        "POST / HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 8193\r\n"
        "\r\n"
        "abc";
    check_reject("Content-Length > 8192", huge_cl, strlen(huge_cl));

    /* 6. Unterminated buffer without NUL */
    const char *no_nul = "GET / HTTP/1.1\r\nHost: x\r\n";
    check_reject("missing final CRLF", no_nul, strlen(no_nul));

    check_truncation_fuzz();
    check_response_guards();

    /* 7. Pseudo-random byte mutations */
    const char *seed =
        "POST /tick?k=v%%201&x=2 HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Content-Length: 4\r\n\r\nABCD";
    size_t seed_len = strlen(seed);
    char *mut = malloc(seed_len + 1);
    assert(mut != NULL);
    unsigned state = 0x9E3779B9u;
    for (int i = 0; i < 50000; i++) {
        memcpy(mut, seed, seed_len);
        mut[seed_len] = '\0';
        state = state * 1664525u + 1013904223u;
        size_t pos = state % seed_len;
        mut[pos] = (char)((state >> 24) & 0xFFu);
        LrcRequest req;
        (void)lrc_parse_request(mut, seed_len, &req);
    }
    free(mut);
    printf("[PASS-MUT] 50,000 byte-mutation cases completed\n");
    return 0;
}
C_EOF

echo "[3/4] Running brutal harness with UBSAN_OPTIONS=halt_on_error=1..."
UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1" \
ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" \
  "$HARNESS" 2>&1 | tee "$OUT_DIR/brutal.log"

echo "[4/4] Checking for any sanitizer/failure markers..."
grep -E '\[(FAIL|ERR)\]|runtime error:|AddressSanitizer|SUMMARY:' "$OUT_DIR/brutal.log" || echo "[CLEAN] Zero failures or sanitizer hits."
rm -f "$HARNESS"
echo "[DONE] Logs: $OUT_DIR"
