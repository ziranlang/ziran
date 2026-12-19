# Current WASM-4 comparison, 19 December

Two attempts were made on 19 December. Neither produces a comparable current
score against the [17 December capture](wasm4-current-20261217.md); both are
retained evidence, and the reasons are recorded here.

## Attempt 1: harness rejected current images

The first run built the cartridge image successfully but aborted before any
timing: the harness's completeness check still required ZX01 header revision
1, while the committed compiler emits revision 2 for this program (public
type descriptors, landed in 4f750e5c5). The image itself was complete — its
length word matches the file size and the authoritative
`zx_image_is_current` reader in `src/zx/image.h` accepts both revisions.
The check now mirrors the reader (d04fbd9ab). The aborted attempt's
artifacts, including its `failed.json`, are retained in
`/mnt/storage/Projects/tmp/ziran-all-bench.k79NIJpR/games/wasm4-capture-20261219-a1`.

## Attempt 2: verified capture under miner load, numeric roots absent

The second run completed the full protocol and passed every internal gate:
nine workloads, four alternating pairs of fresh Chromium browsers, 360 warm
samples per side, 504 checksum-validated brackets, and a ninth diagnostic
browser whose 63 batches matched the stock player. The raw report is
`/mnt/storage/Projects/tmp/ziran-all-bench.k79NIJpR/games/wasm4-current-20261219.json`
(SHA-256 `831abd75dc2bdaf2faab58b1e770162ac96bd23d52673555ec9553ca900fa5f6`,
verified by the harness receipt) and the
[audit](wasm4-current-20261219-audit.json) recomputes the ratios and counts.
Capture and validation both exited 0.

Its headline numbers must not be read as a current score:

- **Stock WASM-4 itself ran about 2× slower than the 17 December capture**
  on every workload (for example horizontal lines 0.00572 ms versus
  0.00291 ms). Chromium is the same version and the cartridge bytes are
  pinned, so the machine conditions differed: the standing CPU miner on this
  host has been running since the evening of 17 December and was active
  throughout.
- **ZX01 linked no numeric WebAssembly roots in this capture** (one numeric
  candidate, zero linked roots, zero attempts), where the 17 December capture
  linked nine roots covering all 189 numeric calls. The draw work therefore
  ran on the JavaScript compiler path. Which roots link is owned by the
  compiler and browser-linker lanes; the image carried 58 bodies versus 31 in
  December, so the eligible set changed upstream as well.

The measured geometric mean of the median ratios was 18.82× (p95 18.51×,
zero ZX wins), combining the load inflation with the missing numeric roots.
Per-workload medians from this capture:

| Workload | ZX01 ms | WASM-4 ms | Median ratio |
| --- | ---: | ---: | ---: |
| Horizontal lines | 0.060078 | 0.005723 | 10.50× |
| Vertical lines | 0.223340 | 0.005879 | 37.99× |
| Spokes | 0.792715 | 0.024375 | 32.52× |
| Rectangles | 0.559570 | 0.045371 | 12.33× |
| Ovals | 1.002500 | 0.047070 | 21.29× |
| Monochrome sprites | 1.172051 | 0.043770 | 26.78× |
| Four-color sprites | 1.188613 | 0.046641 | 25.48× |
| Atlas regions | 0.351191 | 0.017578 | 19.98× |
| Bitmap labels | 0.529395 | 0.082832 | 6.39× |

## Next capture needs

A replacement capture needs a quiet window (the miner paused), and the
numeric-root state that the 17 December capture relied on, or an explicit
decision to publish the JavaScript-path numbers as current. The 17 December
capture remains the published score until then. The retained second attempt
is under
`/mnt/storage/Projects/tmp/ziran-all-bench.k79NIJpR/games/wasm4-capture-20261219-a2`.

## Provenance

Attempt 2 recorded base 15a34bd91 with local changes (`modified: true`) and
the WASM-4 module clean; the compiler state moved during the capture window
(the web suite hours earlier recorded 2cae19de8, itself after this session's
harness commits). Retained inputs: source snapshots before capture
(`inputs-before.json`), the actual compiler executable, both cartridge
artifacts, the bundled ZX browser runtime and the stock player, all verified
unchanged by the harness. The run held the shared performance lock
throughout; no other locked benchmark overlapped it.
