# Lrc (C11) Telemetry & Benchmark Summary

- **Repo:** aminabadpool-maker/Lrc (`main`)
- **Visual:** `docs/lrc_vs_python_visual.svg`
- **Source:** Sampled from: .c5_last.log

| Metric | Lrc (C11, 8 threads) | Python | Ratio |
|---|---:|---:|---:|
| Throughput | 8,150,579 ops/s | 394,840 ops/s | ~20.6x |
| Total Ops Share | 60.0M (90.2%) | 6.5M (9.8%) | Dominant |
| Peak RSS | 3,120 KB (~3.1 MB) | 11,068 KB (~11.0 MB) | ~3.5x lower |

## Thermal Zones
- `thermal_zone0`: static (~37.0°C, unreliable under load)
- `thermal_zone10`: ~+2.7°C rise (36.3°C -> 39.0°C)
- `thermal_zone24`: ~+2.3°C rise (37.0°C -> 39.3°C)
