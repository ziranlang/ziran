# Web numeric linker comparison, 19 December 2026

The updated linker took **15.21% of the control time** across nine drawing
workloads, a 6.58× speedup by geometric mean. Each row compares the same ZX01
cartridge in two fresh Chromium pairs. Both arms used the browser runtime from
`9bf261da8`. The control substituted only `numeric.ts` from `585c5c3c6`.
The [stock WASM-4 capture](wasm4-current-20261219.md) supplied expected
framebuffers. These times compare two Ziran linkers. They do not measure
stock WASM-4 or Shovey.

| Workload | Control (ms) | Updated (ms) | Speedup |
|---|---:|---:|---:|
| Horizontal lines | 0.1950 | 0.0125 | 15.60× |
| Vertical lines | 0.2725 | 0.0725 | 3.76× |
| Spokes | 1.0075 | 0.1650 | 6.11× |
| Rectangles | 0.7500 | 0.1200 | 6.25× |
| Ovals | 1.2700 | 0.1925 | 6.60× |
| Monochrome sprites | 1.3200 | 0.2175 | 6.07× |
| Four-color sprites | 1.2975 | 0.1875 | 6.92× |
| Atlas regions | 0.3925 | 0.0450 | 8.72× |
| Bitmap labels | 0.6375 | 0.1500 | 4.25× |

## Measurement and validation

The [focused driver](../../../tests/numeric/README.md) alternated browser order
and recorded five single-call timings after two warmups per workload in each
browser. Each call performs 96 drawing operations. Reset and checksum work
stayed outside the timer. The table uses ten samples per arm per row. Short
calls are sensitive to browser timer resolution and background CPU load.
This host had concurrent CPU load during the run.

All 315 framebuffer checks matched the stock reference across the four timed
browsers and the diagnostic browser. Of 58 image bodies, 56 had JavaScript
implementations. The updated linker linked 11 of 12 candidates, the control
zero. In the diagnostic, three roots each ran 63 times. All 189 calls
succeeded with zero guard rejections and zero interpreter entries.

The original per-seed counter included the checksum after each draw. A
separate diagnostic moved the counter read ahead of the checksum and verified
one successful numeric entry on every one of the 63 draws. The original
samples and counters remain intact in the [evidence](web-numeric-root-20261219.json).
The new check requires numeric execution on each draw, so a successful reset
or checksum alone cannot pass it.

The independent TypeScript consumer matched all five expected results and
entered numeric code five times. An additional Chromium comparison against
the JavaScript execution path matched 72 cumulative framebuffer checks and
48 TypeScript inputs. The latter included 24 guarded declines for inputs
outside the specialization, including negative zero and fractional values.

All input hashes matched before and after the timed comparison. The evidence
retains those digests, original timings, counters and framebuffer hashes with
local capture paths shortened. The original report SHA-256 is
`52298b5d045b9e6ca1b67d74e40508eb615ccc3373ace389e741f74aa63fe21f`.
