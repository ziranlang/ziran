# Current WASM-4 comparison

In the 17 December Chromium capture, ZX01 took **1.24×** as long as stock
WASM-4 2.7.1 across the nine median ratios and **1.21×** as long across the p95
ratios. Both summaries use the geometric mean. ZX01 was faster on rectangles,
ovals and bitmap labels. Monochrome sprites had the largest remaining gap.

| Workload | ZX01 ms | WASM-4 ms | Median ratio |
| --- | ---: | ---: | ---: |
| Horizontal lines | 0.003203 | 0.002910 | 1.101× |
| Vertical lines | 0.005078 | 0.002891 | 1.757× |
| Spokes | 0.022539 | 0.012012 | 1.876× |
| Rectangles | 0.015352 | 0.022305 | 0.688× |
| Ovals | 0.017441 | 0.023105 | 0.755× |
| Monochrome sprites | 0.038496 | 0.019687 | 1.955× |
| Four-color sprites | 0.038398 | 0.020605 | 1.864× |
| Atlas regions | 0.013086 | 0.007480 | 1.749× |
| Bitmap labels | 0.020313 | 0.036387 | 0.558× |

## What the timer covers

Each call draws 96 operations into a 160 × 160 framebuffer. Both players run
128 calls with the same seed per sample. The report retains the total elapsed
time and divides it by 128 for per-call latency. The timer includes coordinate
calculation, drawing, entry checks, memory synchronization in both directions
and the call loop. Startup, compilation, clearing, checksums and presentation
are outside the timer. These measurements cover drawing into memory only.

Four alternating pairs used eight fresh Chromium 156.0.8078.114 browsers.
Each workload had two warmups and five timed samples per browser, giving 144
warmups and 360 timed samples. Each of the 504 batches matched both an untimed
single call and the stock checksum for its workload and seed over all 6,400
framebuffer bytes. The 63 distinct workload and seed combinations match the
[preceding repeated-call report](wasm4-repeated-20261217.json). The ZX01 image
changed between captures, so their stock ratios cannot isolate a compiler change.

## Execution coverage

A ninth browser checked all 63 combinations separately. It compiled all 31
image bodies to JavaScript and linked all nine candidate numeric WebAssembly
roots. All 189 numeric calls succeeded, with zero guard rejections and zero
interpreter entries. Each draw added one numeric entry. The aggregate counters
record 63 calls each for roots 1, 2 and 3, including reset and checksum calls.
The per-draw kernel maps are empty because the two snapshots shared a mutable
counter object. Only the aggregate counts identify roots. These diagnostics
exclude JavaScript body entry counts, internal Wasm calls and CPU time.

## Frozen inputs and evidence

The harness recorded [48d698025](https://git.waozi.xyz/ziran/ziran/commit/48d698025e0032636dd4fbb9be7757160637757a)
with local changes, including the browser numeric linker subsequently committed
in [b644c5681](https://git.waozi.xyz/ziran/ziran/commit/b644c56819656c0641f3f06e6790d1f4a037971c).
The [WASM-4 module](https://git.waozi.xyz/ziran/wasm4/commit/9f1780ff7b73ee7b4b1a57f35264a8a0dfc456cd)
was clean. All 598 [source hashes](wasm4-projections-20261217-inputs.json),
toolchains and measured artifacts stayed unchanged during capture. The job ran
serially under the shared performance lock on a private display.

| Input | SHA-256 |
| --- | --- |
| Compiler | `517cb8323c3b001bca0ef0e592227946d0ff98bb1d0093f7f76e33868f59aaae` |
| Source snapshot | `0e5d4f65fb3403247f20a9df56a7c8c835fe60b48adfeaeb79a104bf0af2a202` |
| ZX01 cartridge | `76f713da903028681f49d9c5fc4b64ad23738967c627e74673fafb9e14aca59b` |
| Browser bundle | `ae8b1869adad734396e25246c56c62b11ed5e3cc92ecb4f73d88e738f8da946d` |
| Raw report | `ee70427d1f29e3d4428f94a391819df4e24f6fe303dfbe9683473fd5628a5722` |

The [raw report](wasm4-projections-20261217.json) and
[site download](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/wasm4-benchmarks.json) are byte-identical.
The [audit](wasm4-projections-20261217-audit.json) recomputes ratios, normalization
and checksum counts. The [receipt](wasm4-projections-20261217-receipt.json)
identifies the exact report. Capture `50d8433ca6e3c99ab313dfdfaac9967690b6`
and validation `76bb1e0cebca2d9d55c3a2fa080bb8a6a467` both exited 0.
The retained capture is under `/var/tmp/harmony/wasm4-draw-core-1217/final`.
See the [reproduction instructions](../wasm4/README.md).

The earlier single-call attempt `25c2f2b3486ad1a3a2adb135c04ef73c6101` exited 1
when a stock vertical-line measurement rounded to zero. Its artifacts remain at
`/var/tmp/harmony/wasm4-combined-20261217`. The repeated-call protocol measures
both players above timer resolution and keeps that failed attempt separate.
