#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LRC_DIR="${LRC_DIR:-$(cd "$SCRIPT_DIR/.." && pwd)}"
LOG_DIR="${LOG_DIR:-$HOME/lrc_logs}"
TMP_BIN_DIR="${TMPDIR:-${PREFIX:-/data/data/com.termux/files/usr}/tmp}/lrc_ci_bin"

mkdir -p "$LOG_DIR" "$TMP_BIN_DIR"

CC_BIN="${CC_BIN:-cc}"
if ! command -v "$CC_BIN" >/dev/null 2>&1 && command -v clang >/dev/null 2>&1; then
  CC_BIN="clang"
fi

CFLAGS_CI=(
  -std=c11 -Wall -Wextra -Werror -O1 -g
  -fsanitize=address,undefined -fno-omit-frame-pointer
  -I"$LRC_DIR/include"
)

SRCS_CORE=(
  "$LRC_DIR/src/lrc_core.c"
  "$LRC_DIR/src/lrc_router.c"
  "$LRC_DIR/src/lrc_http.c"
)

export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0:halt_on_error=1}"
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}"

STAMP="$(date +%Y%m%d_%H%M%S)"
RUN_LOG="$LOG_DIR/ci_audit_${STAMP}.log"
: > "$RUN_LOG"

TARGETS=(
  "test_body_cap"
  "hunt_lrc_heavy"
  "hunt_lrc_boss"
  "hunt_lrc_nightmare"
)

if [ "${1:-}" = "--only" ] && [ -n "${2:-}" ]; then
  TARGETS=("$2")
fi

run_target() {
  local name="$1"
  local src="$LRC_DIR/tests/${name}.c"
  local bin="$TMP_BIN_DIR/${name}"
  local extra_libs=()

  if [ ! -f "$src" ]; then
    echo "[SKIP] Missing $src" | tee -a "$RUN_LOG"
    return 0
  fi

  if [ "$name" = "hunt_lrc_nightmare" ]; then
    extra_libs+=(-pthread)
  fi

  echo "[BUILD] $name ($CC_BIN)" | tee -a "$RUN_LOG"
  "$CC_BIN" "${CFLAGS_CI[@]}" "${SRCS_CORE[@]}" "$src" "${extra_libs[@]}" -o "$bin"

  echo "[RUN]   $name" | tee -a "$RUN_LOG"
  "$bin" 2>&1 | tee -a "$RUN_LOG"
}

for t in "${TARGETS[@]}"; do
  run_target "$t"
done

echo "[PASS] CI audit complete. Log: $RUN_LOG"
