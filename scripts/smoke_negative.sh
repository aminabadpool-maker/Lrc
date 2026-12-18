#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
BUILD_DIR="$REPO_DIR/build_verify"
mkdir -p "$BUILD_DIR"

INC_FLAGS=(-I"$REPO_DIR/include" -I"$REPO_DIR/src" -I"$REPO_DIR")
CORE_SRCS=$(find "$REPO_DIR/src" -name '*.c' ! -name 'main.c' | sort)

echo "[1/3] Compiling main + core with -Wall -Wextra (check warnings)"
clang -std=c11 -O2 -Wall -Wextra "${INC_FLAGS[@]}" "$REPO_DIR/src/main.c" $CORE_SRCS -o "$BUILD_DIR/lrc_check" -lpthread

echo "[2/3] Running ASan/UBSan on test_body_cap & hunt_lrc_heavy"
for t in test_body_cap test_lrc_dx test_lrc_dx_guard test_lrc_dx_ctx test_lrc_dx_ext test_lrc_dx_crud test_lrc_dx_scale test_lrc_dx_heavy_mix test_lrc_dx_pack2 test_lrc_dx_pack3 test_lrc_dx_pack4 hunt_lrc_heavy; do
  if [ -f "$REPO_DIR/tests/$t.c" ]; then
    clang -std=c11 -O2 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
      "${INC_FLAGS[@]}" $CORE_SRCS "$REPO_DIR/tests/$t.c" -o "$BUILD_DIR/${t}_asan" -lpthread
    "$BUILD_DIR/${t}_asan"
  fi
done

echo "[3/3] Checking git status"
git -C "$REPO_DIR" status -sb
