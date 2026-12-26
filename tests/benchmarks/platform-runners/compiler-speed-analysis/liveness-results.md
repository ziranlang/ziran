# Backward liveness experiment

**Decision** — retain the production reverse sweep. The candidate removes repeated scans, but the measured phase occupies only a few milliseconds of a fresh TSX build. The extra predecessor graph and pending stack did not earn their complexity on these apps.

## Correctness

The transfer adds successor bits that the current block does not define. Starting from local uses, the rows only grow. The first reverse pass consumes all forward edges in dependency order. Above the highest backward edge, no block can depend on a lower row, so those rows are final. Only when the first backward edge appears does the candidate allocate predecessor links for the remaining prefix.

Each visited block links itself into its successors' predecessor lists. When a row grows, every predecessor that already read it is scheduled, and unvisited predecessors will read the new bits on their first visit. A pending block needs only one stack entry because it reads both current successors when popped. A self edge can add no bits to its own row. Duplicate edges need one notification. Block zero has no entry on the stack and its empty row is never written. The stack ends at `UINT32_MAX`, so zero can denote an unscheduled block. The encoder bounds the instruction count by `UINT32_MAX / 4` before analysis, leaving room for two edge IDs per block. The allocation checks its size separately.

Every change adds at least one bit, and no pending predecessor remains at termination. This gives the same least fixed point as the original sweep. The diagnostic reuses the existing branch decoding and the original local uses, definitions and classification. It adds a separate `encode.live` scope around only the fixed point. `encode.counter` remains a sibling scope.

The independent sweep in `liveness-check.c` checks all 4096 ordered successor graphs on three blocks, including absent and duplicate edges, crossed with all 64 one-bit local use and definition assignments. Another 20000 deterministic cases vary register widths, graph sizes, loops, isolated rows and partial last words. Both the bounded sweep and the worklist matched every word, including row zero, and every subsequent flow and spill decision using the existing scalar classifier. Optimized and AddressSanitizer plus UndefinedBehaviorSanitizer runs passed.

## Component timing

`liveness-timing.jsonl` contains nine rotated trials per shape and solver. The timer covers copying local uses into live rows, solving and observing a word. It includes allocation and teardown of the candidate links. Patterns 2 through 6 are forward branches, periodic loops, a whole-graph loop, reversed duplicate edges and one short interior loop. Pattern 3 with eight blocks has no backedge. The worklist beat the original in 14 of 15 median CPU comparisons. The eight-block whole-graph loop regressed from 49.0 to 58.3 ns. The largest synthetic gain came on reversed duplicate edges, where the 256-block sweep needed 131151 ns versus 5108 ns for the worklist. These are component measurements only.

## Application comparisons

The compiler base was `377b402`. `liveness-prebuild.json` hashes the source immediately before Make, including the candidate header. Its binary entry identifies the pre-existing production binary. The application captures identify the newly built diagnostic binary by SHA-256 `652f358d1d8a5e00f6eaa969957afe5fea250c1f5cbd17ed010c87ffbb3144ef`. The existing harness calls the original sweep `scalar` and the candidate `parallel`. Both are single-threaded. Timed rows use fresh direct processes and private XDG directories with the C99 cache disabled. Dependency installation and ZX inspection are outside the timer. Profile pairs bracket the unprofiled trials.

The initial Breeze attempt stopped at row three when the image changed. The first two images matched. The recorded `modules/react/native.c` hash differed from the file on disk when checked after rejection. The raw attempt is retained in `liveness-breeze.json.gz` and excluded from medians.

Each cell lists the original sweep followed by the worklist. Wall, CPU and peak RSS are medians of unprofiled processes. The two live columns give the individual bracketing profile pairs in milliseconds.

| App | Timed pairs | Wall (ms) | CPU (ms) | Peak RSS (KiB) | Live before | Live after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Practice | 5 | 820.568 → 839.378 | 814.168 → 836.362 | 317348 → 317096 | 1.479 → 0.964 | 1.411 → 1.050 |
| Breeze retry | 4 | 1938.811 → 2091.122 | 1898.790 → 2005.164 | 586662 → 586238 | 2.993 → 2.192 | 3.148 → 2.045 |

All 14 Practice images matched one another, as did all 12 Breeze retry images. The worklist saved 0.36–1.10 ms in the measured phase. Both whole-build medians increased. Run-to-run variation exceeded the phase savings, and these short samples cannot establish a causal slowdown. The phase savings alone do not justify maintaining the extra graph structure.

After reversing the diagnostic patch, a serial Make rebuild reproduced the original compiler SHA-256 `255edc5d96d521f9cc162d23ba2d8a54cd8f526786655e3ed7fe7cea2e0972fb`. The profiling suite passed seven image comparisons, nested phases, diagnostics and longjmp handling.

## Reproduction

Run from the project root. For sanitizer coverage, replace `-O3` with `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer` and repeat the default check.

```sh
d=tests/benchmarks/platform-runners/compiler-speed-analysis
cc -std=c99 -O3 -Wall -Wextra -Werror "$d/liveness-check.c" -o "$TMPDIR/liveness-check"
"$TMPDIR/liveness-check"
"$TMPDIR/liveness-check" time
```

The application comparison uses the compiler base above and temporarily changes the shared compiler. Coordinate the build window first. Keep the app inputs fixed throughout each capture.

```sh
python3 -B "$d/liveness-control.py" > "$TMPDIR/liveness.patch"
git -C src/compiler apply "$TMPDIR/liveness.patch"
make -j1 build/ziran-compile
python3 -B "$d/live-input-measure.py" "$d/liveness-practice-new.json.gz" --case practice --runs 5
python3 -B "$d/live-input-measure.py" "$d/liveness-breeze-new.json.gz" --case breeze --runs 4
git -C src/compiler apply -R "$TMPDIR/liveness.patch"
make -j1 build/ziran-compile
python3 -B src/compiler/tools/test_compiler_profile.py
```
