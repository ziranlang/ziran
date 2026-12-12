# WASM-4 versus ZX in Chromium

From the Linux Ziran checkout with initialized submodules, install the repository’s npm dependencies, Node.js 22+, Clang and LLD 19 with wasm32 support, Xvfb, xauth and Chromium. Set `CHROMIUM` if the browser is outside `/usr/bin/chromium`.

```sh
tests/benchmarks/wasm4/run --output /tmp/wasm4-benchmarks.json
```

The launcher uses a private display. The driver installs `wasm4@2.7.1` into a temporary directory. Clang builds `cart.c` with the upstream header, and `w4 bundle` creates a stock HTML player. The harness captures that player’s WebAssembly exports so it can invoke one batch at a time. Ziran compiles the identical C source with the [ZX module](../../../modules/wasm4) and loads the image with Ziran’s web runtime. Both run in cross-origin isolated pages under the same Chromium executable.

As in packaged web builds and the standalone image runner, the ZX engine prepares eligible synchronous functions as JavaScript from decoded ZX instructions before running the cartridge. The compiler keeps register values in local variables and removes temporary records when only their fields are used. Other functions use the instruction interpreter. The cartridge and its drawing implementation both come from the `.zx` image. Browser hosts that set a script content security policy must allow `blob:` modules for this preparation step.

Each of four pairs runs two fresh browsers, alternating which runtime starts first. Each workload gets two warmups and five timed batches of 96 drawing operations. The timer covers only the cartridge’s `draw` call, including coordinate calculation and the drawing API. Reset, checksum, startup, compilation and presenting the screen are outside the timer. Results describe drawing into memory, independent of frame rate.

The seed changes every batch. A rolling checksum covers all 6,400 bytes in the packed framebuffer after every batch, including warmups. Mismatches, unchanging output and incomplete or nonpositive measurements abort the run. The report saves the individual timings, checksums, tool revisions and cartridge hashes. The page compares the median of 20 samples per runtime and workload. Very short timings are sensitive to browser timer resolution and host load.

See [Star Drift](../../../examples/wasm4) to build and play a `.zx` cartridge with input and audio.
