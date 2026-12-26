# Date and time coverage benchmarks

[typescript.json](typescript.json) · 2026-12-26T15:55:47.149383+00:00 · 4 rounds · AMD Ryzen 9 9950X 16-Core Processor

[programs.json](programs.json) · 2026-12-26T15:59:27.498668+00:00 · 4 rounds · AMD Ryzen 9 9950X 16-Core Processor

[conversions.json](conversions.json) · 2026-12-26T15:59:44.751313+00:00 · 4 rounds · AMD Ryzen 9 9950X 16-Core Processor

[datetime.json](datetime.json) · 2026-12-26T16:00:24.624649+00:00 · 4 rounds · AMD Ryzen 9 9950X 16-Core Processor

Each row summarizes fresh processes. Times include startup, imports, execution and output. ZX compilation is separate. Ratios below 1 favor ZX. Each column is the median across matching cases, including the column of paired ZX/original ratios. Peak RSS is in MiB.

| Group | Matched | ZX ms | Original ms | ZX/original | ZX RSS | Original RSS | ZX compile ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| c-time | 1/1 | 1.42 | 0.76 | 1.87 | 3.47 | 1.62 | 26.77 |
| chrono | 1/1 | 1.43 | 0.73 | 1.94 | 3.38 | 1.96 | 26.44 |
| datetime | 6/6 | 9.94 | 18.55 | 0.55 | 7.58 | 13.06 | 180.19 |
| go-time | 1/1 | 1.50 | 1.15 | 1.31 | 3.41 | 2.22 | 26.23 |
| icu | 1/1 | 1.30 | 3.31 | 0.39 | 2.96 | 9.51 | 40.52 |
| java-time | 1/1 | 1.75 | 34.39 | 0.05 | 3.27 | 42.24 | 36.99 |
| libraries | 19/19 | 12.00 | 89.24 | 0.15 | 8.52 | 31.59 | 191.59 |
| lua | 4/4 | 3.63 | 1.04 | 3.63 | 4.44 | 2.10 | 98.87 |
| packages-js | 10/10 | 34.38 | 431.01 | 0.09 | 16.42 | 134.26 | 111.68 |
| packages-ts | 10/10 | 34.54 | 429.55 | 0.09 | 16.71 | 134.40 | 102.19 |
| recurrence | 1/1 | 24.10 | 195.57 | 0.12 | 3.43 | 14.16 | 22.69 |
| stdlib | 20/20 | 12.04 | 13.12 | 1.14 | 8.96 | 10.33 | 196.26 |
| typescript | 466/466 | 5.32 | 21.52 | 0.25 | 4.65 | 48.51 | 56.33 |
| zones | 13/13 | 34.83 | 11.93 | 2.93 | 10.63 | 10.24 | 169.08 |

554 of 554 comparisons matched. ZX had a lower median elapsed time in 518 of the matching cases.

## Largest slowdowns against the originals

- `python_libraries_dateutil_zones_ical` (UTC) took 157.05 ms on ZX and 20.12 ms on the original (7.81×).
- `os-difftime` (UTC) took 3.39 ms on ZX and 0.89 ms on the original (3.82×).
- `os-time` (UTC) took 3.88 ms on ZX and 1.06 ms on the original (3.66×).
- `os-date` (UTC) took 3.87 ms on ZX and 1.08 ms on the original (3.59×).
- `zones-361-400` (UTC) took 38.86 ms on ZX and 11.42 ms on the original (3.40×).
- `calendar_grid` (UTC) took 44.81 ms on ZX and 13.63 ms on the original (3.29×).
- `zones-281-320` (UTC) took 34.83 ms on ZX and 11.24 ms on the original (3.10×).
- `os-clock` (UTC) took 3.10 ms on ZX and 1.01 ms on the original (3.06×).
- `zones-201-240` (UTC) took 34.12 ms on ZX and 11.20 ms on the original (3.05×).
- `zones-121-160` (UTC) took 36.01 ms on ZX and 12.19 ms on the original (2.95×).
