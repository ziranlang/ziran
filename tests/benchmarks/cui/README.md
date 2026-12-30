# CUI surface rendering on Linux

Run from the SDK root with initialized submodules, the normal Ziran compiler
prerequisites, GNU Make, a C compiler, Python 3.10+, npm, Xvfb and xauth.
The launcher clears desktop variables and starts a private display.

```sh
npm run bench:cui -- --parity-only
npm run bench:cui -- --json /tmp/cui-benchmarks.json
```

The first command checks one batch of every scene without saving timings. The
second writes a complete report only after all comparisons succeed. On a shared
benchmark host, prefix either command with `flock /tmp/ziran-ui-benchmark.lock`
to serialize it with other UI measurements.

## What runs

`./ziran build --target zx` compiles [scenes.ts](scenes.ts). The [native
driver](driver.c) loads this image into the SDK interpreter and registers the
production [CUI module](../../../modules/cui). It supplies fixed bounds and
invokes the actual `view` frame and pointer callbacks. The reference path calls
[upstream CUI](../../../modules/cui/UPSTREAM.md) directly from C. The paths use
the same compiled CUI sources, widget options, fonts, 640 × 480 surface, 16 ms
simulation step and single-threaded incremental software renderer. They run in
separate processes. No display refresh or real pointer input is involved.

Each scene begins with one untimed layout frame to establish hit targets. The
counter gets alternating synthetic presses and releases at (40, 28). Its value
must increase exactly once per release. Other scenes generate new values in
code each frame. Both implementations build the widget layout, process input
and rasterize the surface. ZX also executes the app bytecode, converts values,
synchronizes accessibility metadata and collects garbage at the VM threshold.
The timer excludes launch, mounting, the surrounding window layout, presentation
and verification. This measures surface updates on a shared CPU. It does not
predict browser or end-to-end input latency.

## Samples and validation

Each of four pairs starts a fresh process per implementation and scene. Direct
C runs first in pairs one and three. Each process runs two warmup batches and
five measured batches. A sample sums eight frame durations from
`CLOCK_MONOTONIC` in milliseconds. The page compares medians and shows the
nearest-rank p95 of the 20 samples per implementation. Small differences can
reflect scheduling and cache effects.

After each frame the driver hashes all 1,228,800 RGBA bytes outside the timer.
The runner compares the entire sequence across both implementations and all
pairs, including layout and warmups. It rejects missing, unchanged or divergent
frames, invalid timings and failed counter assertions. Each row saves the shared
57-entry `rgbaSha256` sequence once alongside both sets of raw samples. The
report includes source and binary hashes, host information and revisions.

To update the site, review the report, replace `website/site/assets/cui-benchmarks.json`
and pin its harness and module revisions in `website/site/benchmarks.html`. Follow the
[site checks](../../../website/site/README.md#checks) and open `/benchmarks?compare=cui`.

## Text selection conversion

From the SDK root, time the UTF-16 to UTF-8 offset calculation alone. Each
batch maps 256 different positions near the end of a 64 KiB ASCII textarea
with 80-byte lines. Both paths receive the same known length and check the
result against the arithmetic sum. Nine batches alternate order. This excludes
widget layout, text shaping, rendering and event delivery.

```sh
exe=$(mktemp "$TMPDIR/cui-selection-XXXXXX")
cc -O2 -std=gnu99 -ffunction-sections -fdata-sections -Wl,--gc-sections -Imodules/cui tests/benchmarks/cui/selection.c modules/cui/upstream/src/cui_core.c -lm -o "$exe" && "$exe"
rm -f "$exe"
```

## Multilingual ranges and carets

`multilingual.c` compares the mapping routines from CUI `2095535` with the
current adapter in one executable. Each of 128 events maps both ends of a
selection and converts the cursor back to UTF-16. The input contains 4,096
lines of `abé界🥥` plus LF (49,152 UTF-8 bytes). Endpoints move backwards
one row per event. The expected sum follows from 12 bytes and seven UTF-16
units per row. `tests/coverage/cui/editing.c` independently checks both
selection directions, split surrogate pairs and all 64 block alignments.

```sh
exe=$(mktemp "$TMPDIR/cui-multi-XXXXXX")
cc -std=gnu99 -O2 -Imodules/cui tests/benchmarks/cui/multilingual.c -o "$exe" && "$exe"
rm -f "$exe"
```

Local Linux medians with GCC 14.2.0 at `-O2`, nine alternating batches each

| Fixture | Baseline | Before | After | Speedup |
| --- | --- | ---: | ---: | ---: |
| 128 multilingual ranges and carets | `2095535` | 9.461587 ms | 0.403001 ms | 23.48× |
| 256 ASCII offsets | original scalar walk before `2095535` | 19.501953 ms | 0.481381 ms | 40.51× |

These timings isolate conversion on warm inputs. They exclude clipboard I/O,
layout, shaping, painting and browser dispatch. GCC reports vectorizing the
64-byte classification loop with 16-byte vectors. The two rows have different baselines and workloads.

## Pending form events

`events.c` compares the linked queue from CUI `85c3b07` with the production
queue. Each batch submits two updates for each changed field, then looks up
all fields in layout order, half of them unchanged. Both paths clear the
batch after each frame and must return the arithmetic sum of the endpoints.
The benchmark includes queue allocation and cleanup. It excludes text
conversion, widget layout, rendering and host dispatch.

```sh
exe=$(mktemp "$TMPDIR/cui-events-XXXXXX")
cc -std=gnu99 -O2 -Imodules/cui tests/benchmarks/cui/events.c -o "$exe" && "$exe"
rm "$exe"
```

Linux medians in milliseconds from nine alternating runs per size. Each row
covers 8,192 changed fields in total. Small batches fit inside the surface.
The four-field result was slightly slower in this run.

| Changed fields per frame | Frames | Linked | Indexed | Speedup |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 8192 | 0.128821 | 0.100400 | 1.28× |
| 4 | 2048 | 0.095870 | 0.099350 | 0.96× |
| 16 | 512 | 0.334991 | 0.133590 | 2.51× |
| 64 | 128 | 1.219364 | 0.133260 | 9.15× |
| 256 | 32 | 4.607124 | 0.118021 | 39.04× |
| 1024 | 8 | 19.380119 | 0.117901 | 164.38× |

### Four-field noise control

Run the same executable with `control` before removing it. Each of 31 rounds
rotates two copies of the linked measurement and one indexed measurement.
Each sample uses process CPU time for 65,536 four-field frames. Percentages
are paired within the same round. Negative values indicate less time.

| Inline lookup | Linked A ms | Linked B ms | Indexed ms | B vs A median | Indexed vs A median |
| --- | ---: | ---: | ---: | ---: | ---: |
| Loop | 2.092247 | 2.089307 | 2.275301 | +0.31% | +7.31% |
| Unrolled | 2.849084 | 2.579175 | 2.516424 | -5.49% | -12.12% |
| Unrolled repeat | 4.253658 | 4.179984 | 3.630665 | -1.24% | -14.65% |
| Unrolled repeat | 2.962054 | 2.809726 | 2.803465 | -1.40% | -11.09% |

Individual rounds were noisy. The first unrolled control had a 10th to 90th
percentile range of -26.02% to +29.88%. Compare within each run. The regular
nine-run benchmark after unrolling measured 0.071770 to 0.067150 ms at four
fields, 4.566174 to 0.115321 ms at 256 and 18.960687 to 0.105161 ms at 1,024.
