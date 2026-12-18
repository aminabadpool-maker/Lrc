#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="${LRC_DIR:-$HOME/Lrc}"
CC_BIN="${CC_BIN:-cc}"
SRC_FILE="$REPO_DIR/src/lrc_http.c"
OUT_DIR="${PROF_LOG_DIR:-$HOME/lrc_logs/prof_$(date +%Y%m%d_%H%M%S)}"
WORK_DIR="${TMPDIR:-$OUT_DIR}"
OBJ_FILE="$WORK_DIR/lrc_http_prof.o"

mkdir -p "$OUT_DIR"

if [ ! -f "$SRC_FILE" ]; then
  echo "[ERR] Missing source file: $SRC_FILE" >&2
  exit 1
fi

echo "[1/4] Compiling $SRC_FILE with loop-vectorize analysis..."
"$CC_BIN" -std=c11 -O3 -DNDEBUG -Wall -Wextra -Werror \
  -I"$REPO_DIR/include" \
  -Rpass-analysis=loop-vectorize \
  -c "$SRC_FILE" -o "$OBJ_FILE" \
  > "$OUT_DIR/vec_remarks.log" 2>&1 || true

echo "[2/4] Summarizing missed vectorization reasons..."
awk -F'remark: ' '/remark:/ { print $2 }' "$OUT_DIR/vec_remarks.log" \
  | sed -E 's/ \[.*\]$//' \
  | sort | uniq -c | sort -nr | tee "$OUT_DIR/vec_summary.txt"

echo "[3/4] Symbol sizes (sorted descending)..."
if command -v llvm-nm >/dev/null 2>&1; then
  llvm-nm -S --size-sort -r "$OBJ_FILE" | head -n 25 | tee "$OUT_DIR/symbols.txt"
elif command -v nm >/dev/null 2>&1; then
  nm -S --size-sort -r "$OBJ_FILE" 2>/dev/null | head -n 25 | tee "$OUT_DIR/symbols.txt" || true
fi

echo "[4/4] Disassembly branch & call profile..."
DIS_LOG="$OUT_DIR/disasm_hot.txt"
if command -v llvm-objdump >/dev/null 2>&1; then
  llvm-objdump -d --no-show-raw-insn "$OBJ_FILE" > "$OUT_DIR/disasm_full.txt"
elif command -v objdump >/dev/null 2>&1; then
  objdump -d --no-show-raw-insn "$OBJ_FILE" > "$OUT_DIR/disasm_full.txt"
else
  echo "[INFO] Neither llvm-objdump nor objdump found; skipping disassembly." | tee "$DIS_LOG"
  exit 0
fi

awk '
  /<[^>]+>:/ { fn = $0; next }
  /\b(bl|b\.(eq|ne|cs|cc|mi|pl|hi|ls|gt|lt|ge|le)|cbn?z|tbn?z)\b/ {
    insn = $0
    gsub(/^[[:space:]]+[0-9a-f]+:[[:space:]]*/, "", insn)
    split(insn, a, /[[:space:]]+/)
    op = a[1]
    counts[fn "|" op]++
    total[fn]++
  }
  END {
    for (k in counts) {
      split(k, p, "|")
      printf "%6d  %-45s  %s\n", counts[k], p[2], p[1]
    }
  }
' "$OUT_DIR/disasm_full.txt" | sort -nr | head -n 40 | tee "$DIS_LOG"

rm -f "$OBJ_FILE"
echo "[DONE] Profile artifacts saved in: $OUT_DIR"
