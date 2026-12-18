# Lrc Security & Stress Audit Summary

- Date: 2026-12-18
- Environment: Termux (aarch64), ASan + UBSan, `-std=c11 -Wall -Wextra -Werror -O1 -g`
- Change: Clamped `lrc_expected_body_len` in `src/lrc_http.c` to `8192u` bytes.
- Fuzzing (1,000,000 iters): `parsed_ok=647399`, `capped_nonzero=111643`, `over_8192=0`.
- Socket storm (3,000 rounds): `ok=2896`, `resets=104`, `timeouts=0`, `short_reads=0`, `max_resp=118`.
- Pipelining note: `single_resp=152`, `multi_resp=0` (one-shot response per connection).
- Log: `~/lrc_logs/boss_v2_audit_20261218_095718.log`
