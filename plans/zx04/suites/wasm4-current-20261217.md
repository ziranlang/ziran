# Current WASM-4 comparison

The 17 December repeated-call Chromium capture pairs all nine workloads. ZX04
takes **2.99×** as long as stock WASM-4 on the geometric mean of warm medians
and **2.64×** on p95. ZX04 wins **two of nine** median comparisons. Vertical
lines remain the largest gap, at 13.61×.

| Workload | ZX04 ms | WASM-4 ms | Median ratio |
| --- | ---: | ---: | ---: |
| Horizontal lines | 0.004355 | 0.002812 | 1.549× |
| Vertical lines | 0.038281 | 0.002813 | 13.611× |
| Spokes | 0.076016 | 0.011875 | 6.401× |
| Rectangles | 0.020742 | 0.021777 | 0.952× |
| Ovals | 0.021738 | 0.022520 | 0.965× |
| Monochrome sprites | 0.078379 | 0.019375 | 4.045× |
| Four-color sprites | 0.078496 | 0.019824 | 3.960× |
| Atlas regions | 0.025273 | 0.007422 | 3.405× |
| Bitmap labels | 0.099727 | 0.035156 | 2.837× |

Each value is normalized time per cartridge call of 96 drawing operations.
Every sample times 128 calls with the same seed, retaining the elapsed total
and dividing by 128. Both players use the same repetition count. An untimed
single call establishes the expected framebuffer; reset clears it before the
repeated calls. All repeated results match that single-call checksum over all
6,400 bytes. Reset and checksums are outside the timer; the repeated call loop
and memory synchronization are inside. These measure drawing into memory,
independent of displayed frame rate.

Four alternating pairs use eight fresh Chromium 156.0.8078.114 browsers,
with two warmups and five samples per workload: 144 warmups and 360 warm samples.
A ninth browser checks 63 seeded diagnostic calls separately. Its counters show
30 image bodies compiled to JavaScript, nine linked numeric Wasm roots,
189 successful numeric entries, zero guard rejections and zero interpreted
entries. Each drawing call enters one numeric root. These counters do not
count entered JavaScript bodies or internal Wasm calls and do not assign CPU time.

The browser now executes closed drawing graphs in actual WebAssembly. Remaining
gaps may include generated code, storage synchronization and drawing algorithms;
these timings alone cannot attribute their costs. Linux LLVM and
[cleverWASM](cleverwasm-current-20261217.md) use another execution path.

## Timing protocol and retained failure

The initial current-source capture stopped when a stock vertical-lines sample
measured zero at browser timer resolution. Managed job
`25c2f2b3486ad1a3a2adb135c04ef73c6101` exited 1 and its artifacts remain at
`/var/tmp/harmony/wasm4-combined-20261217`. No timing was substituted.

The corrected harness uses fixed repeated batches to measure both players above
timer resolution. This differs from earlier single-call captures, including the
older 6.41× result. Treat this as a fresh stock comparison, not a controlled
before/after speedup. The [same-image linker experiment](web-numeric-root-20261217.md)
is separate evidence; its 3.62× result must not be multiplied into either score.

## Frozen inputs and evidence

Compiler/runtime source was clean at
[99e9ce449](https://git.waozi.xyz/ziran/ziran/commit/99e9ce449319dc6fdaf61ce9731858ca75f88a76).
The updated harness is pinned by its source manifest. All 595 scoped inputs and
actual tool/artifact hashes remained unchanged. Builds and timing ran serially
under the shared performance lock on a private display.

| Input | SHA-256 |
| --- | --- |
| Compiler | `083a0f28ae1570c50ec064927029eb657ef9fda24cfbf3c1d05e7853f82e0ffb` |
| Source snapshot | `636aca0509790fb0f9374a89b8f3ad5ff93b66f4605e604d5fc1a318ab7480da` |
| ZX04 cartridge | `50b2c9ff1bbafc452721ba6be3bac18cfbe0a4b5dd88c978dc8724112779eba0` |
| Browser bundle | `2728c79110592542cc5d54cdae04f6a3f7a7efd487a60866687cc55d74d87e46` |
| Raw report | `25ae72d0be1f63c2dc8c75913f4b4d4c14ce62208fcb00333705d97d43423fec` |

The [raw report](wasm4-repeated-20261217.json) and
[site download](../../../site/assets/wasm4-benchmarks.json) are byte-identical.
The [audit](wasm4-repeated-20261217-audit.json) recomputes ratios, normalization,
checksum counts and frozen artifact hashes. The
[receipt](wasm4-repeated-20261217-receipt.json) identifies the exact report.
Managed capture `dcca155f7b10b28d26d87ab76ad32afc4ff3` and independent audit
`0b14c8bb17de51a6c58944d75a27a4c1cf4d` exited 0.
Artifacts remain at `/var/tmp/harmony/wasm4-repeated-20261217`. Reproduce with the
[retained capture instructions](../../../tests/benchmarks/wasm4/README.md).
