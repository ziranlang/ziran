# Numeric checks

`sh tests/numeric/run.sh` checks native numeric text conversion and locales.
`node tests/numeric/web.ts` exercises the browser numeric linker directly:
immutable arguments versus mutable locals, typed operations, joins, loop-carried
registers, direct calls, capture-free initialized-module calls, exact projected
indices, storage identity and bounds, callbacks, aliases, buffer changes and
publication of stores when a guest throws. It requires actual numeric roots
for supported cases and checks that unsupported observable behavior is rejected.

`consumer.ts` is an independent TypeScript frontend consumer. Its five outputs
can be compared with stock Node by replacing the `ziran` print import with
`console.log` and appending `main()`. The browser regression driver below also
requires successful numeric entries and zero interpreted entries for this image.

Run builds and checks from the canonical checkout through the managed command
service and shared performance lock, with `MAKEFLAGS=-j1` and `JOBS=1`.

For a focused identical-image linker A/B, preserve the control `numeric.ts`
before editing and build the current WASM-4 cartridge and consumer images.
Then use a fresh external work directory:

```sh
node tests/benchmarks/wasm4/numeric.mjs \
  --image /absolute/current/bench.zx \
  --reference /absolute/verified/wasm4-report.json \
  --control /absolute/control/numeric.ts \
  --consumer /absolute/current/consumer.zx \
  --expected /absolute/reference/expected.txt \
  --work /absolute/new/work
```

The driver swaps only the numeric linker in the control bundle. Both arms use
the same image and current JavaScript compiler/runtime. It verifies all nine
workloads and all seven seeded framebuffer checkpoints in every fresh browser,
runs a separate instrumented diagnostic, then measures two alternating pairs
with two warmups and five samples per row. Input hashes must match before and
after. The report retains individual times, checksums and actual entry counters.
Each diagnostic draw must enter a numeric kernel. Per-draw counts exclude
reset and checksum calls, which also run numeric code. The overall profile
includes all three operations. For the full comparison, use the
[four-pair WASM-4 driver](../benchmarks/wasm4/README.md).
