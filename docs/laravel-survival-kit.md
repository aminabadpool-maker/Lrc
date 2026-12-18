# Lrc Survival Kit (for PHP / Laravel Devs)

- **No hidden magic:** ~450 lines of C11 across ~25 functions. Everything happens in explicit structs (`LrcRequest`, `LrcResponse`, `LrcArena`).
- **Expected patterns:** handlers (`*_ctrl`), middleware (`cors_mw`), explicit status codes (200/404/405).
- **Guardrails already in place:** strict port parsing (`strtol`), `Content-Length` cap & non-digit rejection, NUL-terminated fields, and `ASan/UBSan` coverage on `heavy`, `boss`, and `nightmare`.
- **What to check first:** `include/lrc.h`, `src/lrc_router.c`, and `src/main.c`.
