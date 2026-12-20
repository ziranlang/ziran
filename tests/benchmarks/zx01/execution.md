# ZX01 execution and image size, 2026-12

This historical record compares two compilers. Both wrote word-format images,
which no current reader accepts. `execution.py prepare` archives the pinned
revisions, so the record stays reproducible. For current images, see the
[measurements of shipped images](README.md).

The [paired results](execution.json) compare `d60a7f2` with `f5c28ba` after
entry constant sharing and empty transfer elimination together. Both compilers
used the same SDK, modules, spec and runtime from the second revision's lock,
plus the SDK's pinned host and graphics dependencies. Git archives supplied
all inputs. The native host and timing probe were built once for both sides.

| Workload | Bytes before → after | gzip bytes | Peak registers | Warm execution, ms | Cold execution, ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| C word loop | 77,724 → 69,908 | 21,172 → 18,963 | 36 → 42 | 24.93 → 24.12 | 24.91 → 24.18 |
| C signed division | 75,744 → 67,800 | 20,708 → 18,465 | 36 → 42 | 45.12 → 42.01 | 45.15 → 42.00 |
| JavaScript edges | 170,064 → 158,876 | 43,923 → 41,206 | 76 → 79 | 3.12 → 3.09 | 3.09 → 3.08 |
| TS, JS and C Math probe | 217,848 → 204,448 | 56,696 → 53,503 | 205 → 203 | 3.07 → 2.85 | 3.05 → 2.85 |
| TSX counter, launch to label | 4,988 → 4,952 | 1,680 → 1,666 | 47 → 47 | 53.20 → 52.64 | 54.40 → 53.31 |

All five images shrank at gzip level 6 and uncompressed. Sharing literals keeps
values live across blocks. The two C images require six more registers at peak
and JS needs three more. The peak is the largest function's declared register
count. `total` sums declarations across functions and does not measure live memory.

The counter's paired launch change was −0.67 ms warm and −0.76 ms cold.
Both launch intervals and the warm click interval include zero. Cold clicks
were 113 µs faster in pairs (95% interval −176 to −7 µs), smaller than the
polling period and one of 30 comparisons. The JS cold load had
a higher standalone median (1.219 → 1.284 ms), but the median within-pair
change was −40 µs (95% interval −65 to +49 µs). No paired interval lay
entirely above zero. These measurements cannot establish a UI speedup or
rule out small regressions. Results apply to this machine and fixture set.

## Reproduce on Linux

Use a checkout containing the pinned Git objects for the SDK and nested repos,
the Linux SDK compiler and X11 build dependencies, Python 3.11+, python-xlib,
Node, Xvfb, xauth and a local filesystem supporting page eviction. Choose a
new directory on disk outside the checkout. The run keeps the extracted sources,
binaries, two raw counter label crops and paired measurements there.

```sh
bench=tests/benchmarks/zx01/execution.py
work="$HOME/Recovery/zx01-execution"
python3 "$bench" prepare "$work"
python3 "$bench" run "$work" 64
```

`results-64.json` contains the medians. `rows-64.jsonl` contains nanoseconds in
trial order. Each workload has 64 adjacent pairs per cache state. Four-round
cycles balance compiler and cache order. Each sample starts a fresh process on
one allowed logical CPU. Warm reads the entire image, cold requests eviction
of that image alone. Linux `mincore` must confirm every page present or absent
respectively. The executable, libraries, X server and storage device can stay
warm. No system cache flush is involved.

Each timing array gives the two group medians, the median of after minus before
within pairs, then a distribution-free 95% interval for that paired median, all
in microseconds. The sign-test intervals assume independent pairs, are per
comparison and have no multiple-comparison adjustment. No outliers are removed.

* `load` measures open, mapping, ordinary eager decode and unmapping in
  [phases.c](phases.c), built with the SDK's core sources and POSIX host.
* For synchronous programs `run` covers host preparation, `zx_start` and stdout
  flush. `ready` starts before process launch and ends at that flush. This is
  the complete answer including the last checksum. Every byte must match native
  C for words, the typed suite's Python oracle for 1,090 signed divisions,
  Node for JS edges and `43` plus newline for the Math probe. The stock
  `zx-core` also runs each image once against those references.
* For the counter `load` is a separate core probe. The harness conditions the
  image again and launches `ziran-ui` on private Xvfb. `ready` ends when the
  `count: 0` label pixels match a settled baseline. `click` runs from synthetic
  pointer input to matching `count: 1`. Both revisions must match both crops
  exactly on every trial. The harness polls every 0.5 ms plus X11 round trips.
  Fonts and rendering can change the baseline hashes on other machines.
