# tao benchmark

`bench/tao_bench.c` loads a bundle, lays out and paints the first frame, then
injects clicks through a fake platform. Text metrics are deterministic
monospace; there is no X server and no pixel rasterization. The fake platform
counts `apply`/`redraw`, so a click that misses the counter button is visible in
the output.

Run:

    make bench

It reports process CPU for the load plus first frame, then five 100,000-click
runs and the median cost per click. The bundle is re-`stat`ed every loop, so
hot-reload checking is included.

## Local results

Host: AMD Ryzen 9 9950X, Linux x86-64, physical (virtualization `none`).
Ziran 0.10.7 built from source at `32dca3a`; Kryon at `f0b9afd`.
Ziran's site harness normally refuses non-`alpha` hosts; for this local run the
host check was changed to `omega` and one stale source-hash path was fixed. No
website numbers are used. The harness command was:

    ZIRAN_BENCH_HOST=omega python3 scripts/site_library_targets.py \
      --project ../kryon --manifest ../kryon/tests/widget_benchmarks.json --samples 9

Tao counter, no X, 5 trials of 100,000 clicks:

- load + first layout/apply/redraw: ~75 us CPU
- median: **~0.33 us/click** (0.329–0.330 across two runs; per-run range 0.316–0.338)
- every run: `applies=100001`, `redraws=100002`

Kryon widget scenarios, 9 samples, microseconds per two-frame scenario:

| case   | C     | Go    | native ZX | Wasm  | best        |
|--------|-------|-------|-----------|-------|-------------|
| Button | 2.441 | 2.680 | 2.468     | 1.753 | Wasm 1.753  |
| Text   | 1.836 | 1.641 | 2.567     | 2.034 | Go 1.641    |
| Input  | 2.972 | 3.143 | 3.067     | 2.285 | Wasm 2.285  |

Artifacts from the same local runs:

| artifact                  | bytes                  |
|---------------------------|------------------------|
| `build/app-x11`           | 31,184 (text 17,285, BSS 381,976) |
| `build/counter.tao`       | 97                     |
| `build/elements.tao`      | 311                    |
| Kryon C runner            | 189,888–278,792        |
| Kryon Go runner           | 4,322,621–4,525,235    |
| Kryon native ZX bundle    | 1,371,236–2,316,984    |
| Kryon Wasm module         | 1,100,327–1,563,644    |

The workloads are not identical: Kryon's cases exercise full Button/Text/Input
widget behavior over two frames, while tao's number is one counter click —
state update, layout, text formatting and paint-scene generation. Both exclude
rasterization, but Kryon does substantially more widget work. The size columns
also include different things (Kryon runners and bundles carry the widget
library and benchmark host; tao's 31 KB runtime plus 97 B app is the complete
app). Treat these as order-of-magnitude comparisons on this machine, not an
official Ziran benchmark submission.
