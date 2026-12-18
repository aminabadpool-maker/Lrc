#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_ARCHIVE="${1:-${TMPDIR:-/tmp}/lrc_pi_bundle_v0.3.tar.gz}"
STAGE_DIR="$(mktemp -d "${TMPDIR:-/tmp}/lrc_pi_stage.XXXXXX")"
trap 'rm -rf "$STAGE_DIR"' EXIT

mkdir -p "$STAGE_DIR/lrc"
cp -a "$ROOT_DIR/include" "$ROOT_DIR/src" "$ROOT_DIR/tests" "$STAGE_DIR/lrc/"
[ -f "$ROOT_DIR/Makefile" ] && cp -f "$ROOT_DIR/Makefile" "$STAGE_DIR/lrc/"

# Smoke compile check for ARM64 / Linux target flags
CC_BIN="${CC:-cc}"
"$CC_BIN" -std=c11 -D_GNU_SOURCE -Wall -Wextra -O3 \
    -I"$STAGE_DIR/lrc/include" \
    "$STAGE_DIR/lrc/src/main.c" \
    "$STAGE_DIR/lrc/src/lrc_core.c" \
    "$STAGE_DIR/lrc/src/lrc_router.c" \
    "$STAGE_DIR/lrc/src/lrc_http.c" \
    -o "$STAGE_DIR/lrc_pi_smoke"

tar -czf "$OUT_ARCHIVE" -C "$STAGE_DIR" lrc
echo "Bundle ready: $OUT_ARCHIVE ($(du -h "$OUT_ARCHIVE" | cut -f1))"
