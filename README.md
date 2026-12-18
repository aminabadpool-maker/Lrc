# Lrc

Laravel-inspired web micro-framework written in pure **C11** with zero external runtime dependencies.

## Features (v0.1)
- POSIX TCP HTTP server (`lrcd`)
- Per-request `LrcArena` memory allocation
- Basic `GET` / `POST` route registration and dispatch
- AddressSanitizer & UBSan build target (`make asan`)

## Quick Start
```bash
make asan
./lrcd
```

## Design Notes: Laravel vs. Django (and Why `Lrc` Exists)
`Lrc` is inspired by **Laravel**'s ergonomics (clean routing, middleware pipeline, request/response lifecycle, and Blade-like templates), not a clone of **Django**.
- **Is "Laravel == Django" accurate?** Only at a very high level (both are full-featured web frameworks with routing, ORMs, and templating). Technically, they differ in language (**PHP** vs. **Python**), architecture (**MVC** + Service Container/Facades vs. **MTV** + batteries-included conventions), and ORM/tooling design.
- **Why C11?** Both PHP and Python carry runtime, memory, and deployment overhead that `Lrc` avoids with a zero-dependency C11 core and per-request arena allocation.

<!-- LRC_FRAMING_NOTES -->
## Security & Framing Notes

- **Body length cap:** `lrc_expected_body_len` clamps expected body length to `8192` bytes (`LRC_MAX_BODY_LEN`), including oversized or `UINT64_MAX` `Content-Length` headers.
- **Connection model:** `lrc_listen` operates on a one-shot response model per connection (HTTP pipelining is not supported).
- **Verification:** Audited with `ASan + UBSan` (`-std=c11 -Wall -Wextra -Werror`) across fuzzing, multi-threaded socket storms, and `tests/test_body_cap.c`.
