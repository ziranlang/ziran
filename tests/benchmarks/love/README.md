# LÖVE versus ZX

Run this from the root of a Linux checkout with stock LÖVE 11.5, Python 3.10+, Xvfb, xauth, Mesa software rendering and the normal native Ziran LÖVE and audio dependencies installed.

```sh
tests/benchmarks/love/run --output /tmp/love-benchmarks.json
```

Set `LOVE` to the stock executable if it is outside `PATH`. The launcher creates a private display. The driver packages `main.lua` at the root of a `.love` archive and compiles that same file with `./ziran build --target zx`. It runs the archive in stock LÖVE and the image through `./ziran run`. All module calls use the production APIs. The benchmark needs no project-specific game code or configuration.

Each of four pairs starts two fresh processes in sequence. The first process alternates between the two runtimes. Every process warms up each workload twice, then times five batches with `love.timer.getTime`. Each invocation checks its result, including warmups. The driver refuses incomplete runs and retains failed assertions as errors in the JSON, returning nonzero. A failure in any batch disqualifies that workload from speed comparisons.

Times cover the work inside each Lua function, including object creation and internal checks. The final comparison against the expected result runs after the timer stops. Graphics include RGBA readback on Mesa llvmpipe with two worker threads. Audio tests cover PCM data in memory. File operations measure a temporary save directory on the host filesystem without forcing a disk sync. These timings omit build time, launch, display refresh and audio playback. A run on a shared host can have scheduling and cache noise. Inspect the raw samples and repeat on your target hardware before making performance claims.

To refresh the website, review the JSON and replace `site/assets/love-benchmarks.json` with the complete run. The page computes medians and comparisons from the samples. Preserve errors, refresh the site assets and check the page as described in `site/README.md`.
