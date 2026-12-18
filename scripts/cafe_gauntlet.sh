#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
OUT_DIR="${GAUNTLET_LOG_DIR:-$HOME/lrc_logs/gauntlet_$(date +%Y%m%d_%H%M%S)}"
TMP_HARNESS="${TMPDIR:-$OUT_DIR}/lrc_cafe_adversarial"

mkdir -p "$OUT_DIR"

echo "[1/4] Running baseline ASan/UBSan audit..."
LOG_DIR="$OUT_DIR/ci" TMPDIR="$OUT_DIR" CC_BIN="$CC_BIN" "$REPO_DIR/scripts/ci_audit.sh"

echo "[2/4] Building adversarial HTTP parser gate..."
mapfile -t SRC_FILES < <(find "$REPO_DIR/src" -name '*.c' ! -name 'main.c' | sort)
if [ "${#SRC_FILES[@]}" -eq 0 ]; then
  echo "[ERR] No library .c files found under $REPO_DIR/src" >&2
  exit 1
fi

"$CC_BIN" -std=c11 -O2 -Wall -Wextra -Werror \
  -fsanitize=address,undefined \
  -I"$REPO_DIR/include" \
  -x c - "${SRC_FILES[@]}" -o "$TMP_HARNESS" <<'C_EOF'
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lrc.h"

static int parse_req(const char *raw) {
    LrcRequest req;
    return lrc_parse_request(raw, strlen(raw), &req);
}

int main(void) {
    /* 1. CL + TE smuggling must be rejected */
    const char *cl_te =
        "POST / HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 5\r\n"
        "Transfer-Encoding: chunked\r\n"
        "\r\n"
        "5\r\nhello\r\n0\r\n\r\n";
    assert(parse_req(cl_te) != 0);

    /* 2. Conflicting duplicate Content-Length must be rejected */
    const char *dup_cl =
        "POST / HTTP/1.1\r\n"
        "Host: x\r\n"
        "Content-Length: 4\r\n"
        "Content-Length: 99\r\n"
        "\r\n"
        "test";
    assert(parse_req(dup_cl) != 0);

    /* 3. obs-fold header continuation must be rejected */
    const char *obs_fold =
        "GET / HTTP/1.1\r\n"
        "Host: x\r\n"
        "X-Test: part1\r\n"
        " part2\r\n"
        "\r\n";
    assert(parse_req(obs_fold) != 0);

    /* 4. NUL byte inside header value must be rejected */
    static const char nul_hdr[] =
        "GET / HTTP/1.1\r\n"
        "Host: x\r\n"
        "X-Evil: ok\0bad\r\n"
        "\r\n";
    LrcRequest req;
    assert(lrc_parse_request(nul_hdr, sizeof(nul_hdr) - 1, &req) != 0);

    /* 5. CRLF injection in extra_headers must fail response build */
    LrcResponse res;
    memset(&res, 0, sizeof(res));
    res.status = 200;
    snprintf(res.extra_headers, sizeof(res.extra_headers), "X-Inject: 1\r\nSet-Cookie: evil=1\r\n");
    res.body = "{}";
    res.body_len = 2;
    char out[512];
    assert(lrc_build_http_response(&res, out, sizeof(out)) == 0);

    /* 6. Sane baseline request must still pass */
    const char *good =
        "GET /health HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "\r\n";
    assert(parse_req(good) == 0);

    printf("[OK] cafe_gauntlet adversarial HTTP assertions passed\n");
    return 0;
}
C_EOF

echo "[3/4] Running adversarial HTTP assertions..."
ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" \
UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1" \
"$TMP_HARNESS" | tee "$OUT_DIR/adversarial_http.log"

echo "[4/4] Checking for any leftover compiler/sanitizer warnings in recent log..."
grep -iE "warning:|runtime error:|AddressSanitizer|SUMMARY:" "$OUT_DIR/ci/"*.log "$OUT_DIR/adversarial_http.log" 2>/dev/null || true

rm -f "$TMP_HARNESS"
echo "[DONE] Gauntlet logs saved in: $OUT_DIR"
