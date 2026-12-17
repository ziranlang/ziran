# Current WASM-4 comparison

The fresh Chromium capture on 17 December 2026 measured all nine drawing
workloads. The geometric mean of ZX04 time / stock WASM-4 time is **6.41×** for
warm medians and **5.79×** for p95. ZX04 won none of the nine workloads.

| Workload           | ZX04 ms | WASM-4 ms | Median ratio |
| ------------------ | ------: | --------: | -----------: |
| Horizontal lines   |  0.1400 |    0.0400 |        3.50× |
| Vertical lines     |  0.1800 |    0.0625 |        2.88× |
| Spokes             |  0.2675 |    0.0425 |        6.29× |
| Rectangles         |  0.2900 |    0.0500 |        5.80× |
| Ovals              |  0.3575 |    0.0650 |        5.50× |
| Monochrome sprites |  0.4750 |    0.0425 |       11.18× |
| Four-color sprites |  0.3950 |    0.0325 |       12.15× |
| Atlas regions      |  0.1400 |    0.0150 |        9.33× |
| Bitmap labels      |  0.4275 |    0.0600 |        7.12× |

The values describe batches of 96 drawing calls, not complete displayed frames.
Very short browser timings are sensitive to timer resolution and host load.
Each workload's median uses 20 samples; p95 is the nineteenth ordered sample.
Aggregate ratios are geometric means across the nine workload ratios.

## Why native improvements do not establish a browser win

Stock WASM-4 2.7.1 runs a Clang 19 `-Oz` WebAssembly cartridge in its stock
player. Ziran compiles the same C source into a ZX04 image and loads it through
the normal browser runtime. The separate diagnostic found 31 image bodies,
31 JavaScript compiled bodies, eight numeric candidates and **zero linked
numeric WebAssembly roots**. All 63 diagnostic drawing batches recorded zero
numeric attempts and zero interpreter entry calls.

This capture therefore exercised the JavaScript compiler path without observed
numeric kernel or interpreter entries. Static compiled-body counts do not
count entered JavaScript bodies. The diagnostic does not assign CPU time to
calls, guards or drawing operations. Investigation of numeric linking and the
JavaScript path is needed to explain their respective costs; these measurements
alone cannot supply that attribution. Linux native LLVM gains in the
[cleverWASM comparison](cleverwasm-current-20261217.md) are a different execution
path and do not predict this result.

## Validation and scope

Four pairs alternated starting engines in eight fresh Chromium
156.0.8078.114 browsers on the same AMD Ryzen 9 9950X host. Each browser ran two
warmups and five timed batches for every workload: 144 warmups and 360 warm
samples in total. All 504 batches validated rolling checksums over the full
6,400-byte framebuffer, with changing seeds and identical output across engines
and pairs. A ninth fresh ZX browser ran the 63 seeded batches with counters
enabled and validated the same checksums. Its times do not enter the score.

The timer covers only the cartridge draw call, including coordinate calculation
and drawing into memory. Reset, checksum, startup, compilation and presentation
are outside the timer. The diagnostic observes numeric root attempts and
interpreter boundary calls; it does not count internal Wasm graph calls or
JavaScript body entries. No numeric memory synchronization was observed because
no numeric roots linked in this image.

The launcher used a private Xvfb display, with desktop environment variables
unset. Builds and timing held the shared performance lock and used serial
builds. All 593 scoped source inputs, actual compiler, toolchain and retained
artifact hashes stayed unchanged during capture.

## Frozen inputs and evidence

The source base was [6edd25e933b4](https://git.waozi.xyz/ziran/ziran/commit/6edd25e933b415cdf14d111fa11ab04808caf8c7)
with contemporaneous modified compiler inputs. The WASM-4 module was clean at
`062b77a8d4e2f5b20e59f9cb5116a332bbe959af`. Package-management changes landed
between the cleverWASM and WASM-4 captures, so their compiler hashes differ.
The common source snapshots differ only in `package_update.c`, `packages.c`
and `packages.h`; no common runtime or Python source changed between them.
Each capture independently froze and verified its own inputs.

| Input                      | SHA-256                                                            |
| -------------------------- | ------------------------------------------------------------------ |
| Compiler                   | `9f53f015f9af9ee848fe59f89ee94a5ab69ef8800f13a48e43c7cfa7a3432b51` |
| Source snapshot            | `592fb165fa5cf0fe1972f962ac5fa8cc4e12f461772a0c7fa2a180fe694f3535` |
| C cartridge                | `9f66b2f00088927fa887a0143e3d66916fd2b55a0286e793fd8aa4c478159857` |
| Stock Wasm cartridge       | `c3fb3459b30cf7ca53472ef1339c153f61a1348865aa90c764ceb3226f133a81` |
| ZX04 cartridge             | `14bfffc334bdfcf7a0df1109a96b14953a7981050bcc514bf1e9055f0fc17102` |
| Bundled ZX browser runtime | `92e7d27d67de923096e68f875ed11a10f27dedbd90706d1610772058330219d2` |
| Raw report                 | `e96ceecb7cc1b978dc0f8589652cb6bec4d6dcbfb9c62734df9797b3e34d274b` |

The [raw report](wasm4-current-20261217.json) and
[site download](../../../site/assets/wasm4-benchmarks.json) are byte-identical.
The [artifact audit](wasm4-current-20261217-audit.json) recomputes all displayed
ratios and checks the retained artifacts and sample/checksum counts. The
[receipt](wasm4-current-20261217-receipt.json) pins the exact report hash.
Full artifacts and before/after manifests remain in
`/var/tmp/harmony/wasm4-current-20261217`.

Managed capture `b5aa61348aa1442b11e347eeba8ebfabd49d` exited 0. Private browser
check `80120668952d9649bf2b637561d686336396` exited 0, verifying the exact raw
download, both metrics, all nine chart ratios, three chart views, keyboard
selection, group filters and six light/dark layouts. Retained phone screenshots
were also inspected. Reproduce through
the managed project command service, respecting resource admission and the
shared lock, as documented in the [harness](../../../tests/benchmarks/wasm4/README.md):

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 MAKEFLAGS=-j1 JOBS=1 \
  flock /tmp/zx04-perf.aI5Mzl3l/bench.lock \
  tests/benchmarks/wasm4/run --output /absolute/new/report.json \
  --work /absolute/new/artifact-directory --keep --offline
```
