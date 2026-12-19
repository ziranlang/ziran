# WASM-4 versus ZX in Chromium

From the Linux Ziran checkout with initialized submodules, install the repository’s npm dependencies, Node.js 22+, Clang and LLD 19 with wasm32 support, Xvfb, xauth and Chromium. Set `CHROMIUM` if the browser is outside `/usr/bin/chromium`.

```sh
tests/benchmarks/wasm4/run --output /tmp/wasm4-benchmarks.json
```

For a retained capture, pass `--work /absolute/new/directory --keep`. The
directory must not already exist: check submitted jobs and saved receipts
before retrying. `--offline` requires the pinned stock package and its
dependencies to be available in npm's cache. Run through the managed project
command service and the shared performance lock; use `MAKEFLAGS=-j1` and
`JOBS=1`. The driver admits a 4 GiB task allowance with another 2 GiB of host
headroom.

The launcher uses a private display. The driver installs `wasm4@2.7.1` into a temporary directory. Clang builds `cart.c` with the upstream header, and `w4 bundle` creates a stock HTML player. The harness captures that player’s WebAssembly exports so it can invoke one batch at a time. Ziran compiles the identical C source with the [ZX module](../../../modules/wasm4) and loads the image with Ziran’s web runtime. Both run in cross-origin isolated pages under the same Chromium executable.

The ZX browser runtime compiles eligible numeric call graphs to WebAssembly
once the modules have initialized. Each entry checks the argument types,
function bindings, folded global values and storage identities it depends on.
Typed C loads and stores use the same live linear memory as JavaScript frames,
including after memory grows. For packed integer arrays, the timer also covers
copying inputs into WebAssembly memory and copying modified blocks back.

Other functions use the JavaScript compiler or interpreter. The cartridge and
drawing implementation both come from the `.zx` image. Browser hosts with a
script content security policy need `blob:` modules and WebAssembly compilation
enabled.

Each of four pairs runs two fresh browsers, alternating which runtime starts first. Each workload gets two warmups and five timed samples. A timed sample repeats the cartridge’s `draw` call 128 times, each with the same seed and 96 drawing operations. Both runtimes use the same fixed repetition count so short stock calls remain measurable. The report retains each bracket's `elapsed_ms` and divides by 128 for its per-call `ms`. These repeated-call measurements are a different timing protocol from earlier single-call captures; compare the two runtimes within the same capture.

The timer includes coordinate calculation, the drawing API and the repeated call loop. Before each bracket, an untimed single call establishes its expected framebuffer, then reset clears it. The repeated calls must produce that same checksum. Reset, checksum, startup, compilation and presenting the screen are outside the timer. Results describe drawing into memory, independent of frame rate.

The seed changes every batch. A rolling checksum covers all 6,400 bytes in the packed framebuffer after every batch, including warmups. Mismatches, unchanging output and incomplete or nonpositive measurements abort the run. The report saves the individual timings, checksums, tool revisions and cartridge hashes. The page compares the median of 20 samples per runtime and workload. Very short timings are sensitive to browser timer resolution and host load.

The retained directory includes the source snapshots before and after the
capture, the actual compiler executable, both cartridge artifacts, the bundled
ZX browser runtime and the stock player. Source, compiler, toolchain and artifact
hashes must remain unchanged. `receipt.json` records the verified report's exact
SHA-256; failures retain `failed.json` and the available artifacts.

After all eight timed browsers close, a ninth fresh ZX browser runs the same
63 seeded batches with counters enabled. Its checksums must match the stock
player. This separate diagnostic records numeric root attempts, successful
kernel calls, guard rejections and interpreter entry calls. Per-draw deltas
exclude reset and checksum calls. Static image body, JavaScript compiled body,
numeric candidate and linked root counts describe available bodies; they are
not executed body counts. The counters do not measure JavaScript body entries,
internal WebAssembly graph calls or CPU time, and the diagnostic's timings do
not enter the score.

See [Star Drift](../../../examples/wasm4) to build and play a `.zx` cartridge with input and audio.
