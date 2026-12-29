# Linux runner text output

From the SDK root, run `make build/ziran-run`, `./ziran build tests/benchmarks/runner-text/output.ts -o build/runner-text.zx` and `python3 tests/benchmarks/runner-text/measure.py`. The script checks the entire output once, then measures 11 launches with stdout directed to `/dev/null`. It includes startup and shutdown and excludes compilation and terminal rendering.

On Linux x86-64 the same image printed 1,024 lines of 64 KiB each. With runtime `981e559` the median was 36.05 ms. With `96e501a` it was 7.19 ms. This workload isolates sustained ASCII output. It does not measure UI rendering or general interpreter throughput.

## Forward and reverse searches

Build with `./ziran build tests/benchmarks/runner-text/search.ts -o build/runner-search.zx` and run `python3 tests/benchmarks/runner-text/search.py`. Optional runner paths after the script name select executables to compare. Each executable runs 12 times in alternating order. Every run checks the sum of match offsets and missing-pattern results in a log containing 4,096 Unicode rows. The times include process startup and shutdown.

On Linux x86-64, 12 alternating launches per installed runner gave these medians for the same image, including the shell launcher. Runner `54db4dc` took 35.48 ms and `5b94977` took 4.55 ms. The slowest new launch took 40.50 ms. This comparison measures long log searches only.

With AVX-512BW available and the native launcher installed, the same comparison gave 34.72 ms for `54db4dc` and 2.05 ms for `bb955a2` (16.9×). A separate run comparing `54db4dc` against `~/.local/bin/zx` gave 33.19 ms and 1.92 ms. Both runs used the unchanged `runner-search.zx` (SHA-256 `96915a9cf319bdbacc5c9f56856c132a0d0607ff88b2bc9588b46adf6026861e`), with 12 launches per executable per run. These timings include both the search and launcher changes.

## Vector operations and interpreter dispatch

From the SDK root, run `make -C zx-runtime -j1 build/libzx.a` and
`python3 tests/benchmarks/runner-text/vector_compare.py`. The comparison needs
Node with TypeScript support and the three runtime commits in local Git history.
It compiles the changed interpreter, value and native units directly from Git,
including both changed headers. All versions use the same remaining archive
members, console host and current compiler. Each TypeScript program becomes one
ZX image. Every launch must match Node, including the Unicode output.

Linux x86-64 with AVX-512BW, GCC `-O2`. Times are launch-to-exit medians in
milliseconds across 16 measured launches per host after two warmups. The host
order alternates. Compilation is excluded.

| Program | Original `5566539` | Relative dispatch `ad55946` | Vector loops `585f801` |
| --- | ---: | ---: | ---: |
| `dispatch.ts` | 19.878 | 19.645 | 18.670 |
| `vector-views.ts` | 23.264 | 23.298 | 4.113 |

The first program combines calls, branches, arithmetic and array loads. Its small
dispatch-only difference varied in related tests. The second exercises forward,
reverse and missing searches, dense numeric comparisons and in-place reversals.
The measured 5.66× improvement applies to that workload.

For individual loops, `zx-runtime/tests/benchmarks/runner-loops.c` uses 16,384
items and 2,048 repetitions with GCC `-O2`, function and data sections, and
linker garbage collection. Eight alternating before/after runs on the same
machine gave these median CPU times, in nanoseconds per item.

| Operation | Before | After |
| --- | ---: | ---: |
| Missing unsigned byte | 0.340 | 0.007 |
| Reverse bytes into a separate buffer | 2.119 | 0.018 |
| Decode a run of two-byte UTF-8 sequences | 2.687 | 0.102 |
| Encode the same run | 0.846 | 0.076 |
| Trace numeric roots | 0.193 | 0.061 |

`android-heap.c` on x86-64 measured 8.125 and 8.160 ns per allocation in the
same comparison. Clearing the header with SSE2 showed no measurable benefit.
The separate `tests/benchmarks/gui/solid-blend.c` comparison checked 3,000
spans for exact output, including their guard pixels. One 1,024-pixel span
benchmark measured 9.79 ns per pixel for `fragment` and 0.84 for `blend_solid`.
This covers translucent solid fills only.

## Floating-point array searches

Run `make -C zx-runtime -j1 build/libzx.a` and
`python3 tests/benchmarks/runner-text/vector_compare.py --float-search` from the SDK root.
The script alternates two console hosts, checks every launch against Node and
reports the median of 16 launches per host after two warmups. Each host runs
the same compiled image for each case. Times include startup and shutdown.

On Linux x86-64 with AVX, `float-search.ts` took 142.452 ms at `d41db40` and
41.402 ms at `53861d9` (3.44× faster). It searches 32,771-element Float32 and
Float64 arrays in both directions, including misses and `includes(NaN)`.
The separate `vector-views.ts` control took 10.042 ms and 9.444 ms respectively.
These timings apply to the measured workloads only.

Use `python3 tests/benchmarks/runner-text/vector_compare.py --avx512` after the
same archive build to compare AVX with AVX-512F on a supported Linux x86-64 CPU.
In one alternating run, `float-search.ts` took 22.090 ms at `109cbfd` and
16.319 ms at `4210f75` (26.1% less time). The `vector-views.ts` control took
3.309 ms and 3.249 ms. Compare medians within each run because system load and
other runtime changes affect absolute times across runs.

The `--avx512` comparison now includes four-vector batches. In a single run on
Linux x86-64, median launch-to-exit times in milliseconds were as follows.

| Image | AVX `109cbfd` | AVX-512 `4210f75` | Four vectors `ffbf91f` |
| --- | ---: | ---: | ---: |
| `float-search.ts` | 23.041 | 16.250 | 7.736 |
| `vector-views.ts` | 3.397 | 3.271 | 3.271 |

Batching cut the long float search workload's median by 52.4%. The control
median was unchanged at this precision. Each launch matched Node's output.
