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

## Benchmark & Thermal Telemetry (`main` @ `475e153`)

Snapshot from Termux (`aarch64`) comparing `Lrc` (C11, 8 threads) against the Python reference workload (`BOSS_PY_ROUNDS=2000000`), plus real SoC thermal logging in `scripts/cafe_stress_max.sh`.

| Metric | Python (1-thread) | `Lrc` (C11, 8-thread) | Takeaway |
| :--- | :--- | :--- | :--- |
| **Total Ops** | `6,500,000` | `60,000,000` | ~9.23x workload |
| **Wall Time** | `16.2739s` | `7.3126s` | ~2.23x faster wall clock |
| **Throughput** | `399,413 ops/s` | `8,205,042 ops/s` | ~20.54x higher ops/s |
| **CPU Utilization** | `99.9%` (`16.25s`) | `741.7%` (`54.24s`, `sys=0.03s`) | Near-zero kernel overhead |
| **Peak RSS (`maxrss`)** | `11,120 KB` (~10.9 MB) | `3,168 KB` (~3.1 MB) | ~3.51x lower memory |

### Thermal Sensor Notes
- `thermal_zone0` (`pm6125-tz`) stayed flat at `37000` (37.0°C) during runs and is not used as the sole throttling indicator.
- `scripts/cafe_stress_max.sh` logs `tz0_raw`, `tz10_cpu13` (`cpu-1-3-usr`), and `tz24_cpumax` (`hepta-cpu-max-step`). In a `2000000`-round check, `tz10_cpu13` moved from `38.2°C` to `49.0°C` and `tz24_cpumax` from `37.8°C` to `49.8°C` without throughput collapse.
- `thermal_zone20` (`camera-therm-usr`, `935488`) is excluded as an invalid/out-of-range reading.

![Lrc vs Python](docs/lrc_vs_python_visual.svg)

## Why `Lrc` (C11) Instead of Heavy Frameworks (like Laravel)

`Lrc` and full-stack web frameworks solve different problems:

- **Where frameworks fit:** Rapid CRUD panels, built-in auth/ORM/queues, and standard business workflows where delivery speed matters more than runtime overhead.
- **Where `Lrc` fits:** Tight memory budgets, zero runtime dependencies, predictable latency, and high-throughput workloads on constrained hardware (`aarch64` / Termux).
- **Verified baseline (`main`):** ~20.6x throughput advantage over Python (~8.15M–8.20M vs ~395k–399k ops/s), ~3.5x lower peak RSS (~3.1 MB vs ~11 MB), and thermal tracking via `thermal_zone10` / `thermal_zone24` (see `docs/lrc_vs_python_visual.svg` and `docs/lrc_telemetry_summary.md`).

Architecture rule of thumb: keep heavy UI/admin layers separate from the core C11 engine instead of forcing every request through framework overhead.
