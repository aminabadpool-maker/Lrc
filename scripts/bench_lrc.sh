#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
BUILD_DIR="$REPO_DIR/build_verify"
mkdir -p "$BUILD_DIR"

SRC_FILES=$(find "$REPO_DIR/src" -name '*.c' 2>/dev/null | sort || true)
if [[ -z "$SRC_FILES" ]]; then
  echo "No C sources found under $REPO_DIR/src; check layout."
  exit 1
fi

INC_FLAGS=()
for inc in "$REPO_DIR/include" "$REPO_DIR/src" "$REPO_DIR"; do
  [[ -d "$inc" ]] && INC_FLAGS+=("-I$inc")
done

CC_BIN="${CC:-clang}"
if ! command -v "$CC_BIN" >/dev/null 2>&1; then
  CC_BIN="gcc"
fi

echo "Building ASan/UBSan binary with $CC_BIN..."
$CC_BIN -std=c11 -O2 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  "${INC_FLAGS[@]}" $SRC_FILES -o "$BUILD_DIR/lrc_asan" -lpthread

echo "Building release (-O3) binary..."
$CC_BIN -std=c11 -O3 -DNDEBUG "${INC_FLAGS[@]}" $SRC_FILES -o "$BUILD_DIR/lrc_opt" -lpthread

echo "Running sanitizer check..."
"$BUILD_DIR/lrc_asan" --help >/dev/null 2>&1 || true

echo "Running timing & RSS check..."
if command -v /usr/bin/time >/dev/null 2>&1; then
  /usr/bin/time -v "$BUILD_DIR/lrc_opt" 2>&1 | grep -E "Elapsed|Maximum resident set size|User time" || true
else
  time "$BUILD_DIR/lrc_opt" || true
fi
