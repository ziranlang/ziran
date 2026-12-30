# Shared C99 checks and client benchmarks

The [core directory](../../../website/site/core.html) lists every core registered in
[the SDK catalog](../../../modules/catalog.json). All entries link to source
and frontend examples. Only measured clients have performance reports.
The [compatibility inventories](../../coverage/README.md) measure public APIs separately.

## Add a benchmark

Follow the [module guide](../../../modules/compatibility.md) first. Add a direct
C99 check to `direct.c` or an equivalent ZX check in `run.py`. Add a deterministic
`clients/NAME.py` workload with 16 observations and a matching `BENCHMARKS` entry
in `website/scripts/site_core.py`. Record a fresh comparison below, inspect each result
and review changes to the baseline. Keep all existing clients. A new core
appears in the directory even before it has a measured workload.

## Reproduce a measurement

Use a Linux checkout with the pinned modules initialized, the SDK build tools,
Python 3.11 or newer, NumPy available under `python3 -I`, Node dependencies
installed with `npm ci` and Chromium available at `/usr/bin/chromium` or `$CHROMIUM`.

```sh
npm run bench:core -- --output /tmp/ziran-core.json
```

[Direct checks](direct.c) compile with the host C99 compiler. The
[CSV check](direct-csv.c) calls the parser on ZX. For each module a
[Python client](clients/) produces 16 observations in an isolated CPython
process. The math client uses NumPy. The runner compiles each client once,
checks the Linux ZX interpreter against the reference, packages the same image
for the browser and compares the output in headless Chromium on loopback.
It rejects a changed image hash or a changed module revision during capture.
The report includes source and executable hashes, target versions and raw samples.

Each timing covers a fresh Linux process from launch to exit, including the
measurement launcher, imports, startup and output. Compilation and packaging
are excluded. The clients run nine times in alternating order. The reports
show median elapsed time and the highest peak resident set size for each
runtime. Library startup can dominate this small workload. Use a dedicated
kernel benchmark before attributing a difference to an algorithm. ZX heap
and interpreted call counts come from a separate instrumented run.

Review output, resource changes, module revisions and the graph before replacing
`website/site/assets/core-results.json`. Update the descriptions in `website/scripts/site_core.py`
when a workload changes. Run `npm run site:core` to refresh the pages and sitemap.
Keep consumer links in sync with the [coverage generator](../../../scripts/site_coverage.py).

## Inverse error and Gaussian functions

Compile `tests/benchmarks/core/inverse-normal.c` with `cc -O2 -std=c99` and
link with `-lm`. Each process times 65,536 equally spaced interval midpoints
per function, then checks each result through the forward function. The table
shows median process CPU nanoseconds per call across five runs on Omega.
Baseline revisions were math `d4fdc06` and statistics `a418f99`. The new
revisions are math `be04f3b` and statistics `2aa0a73`.

| Function | Before | After | Speedup |
| --- | ---: | ---: | ---: |
| Inverse erf | 386.32 | 6.62 | 58.4× |
| Inverse erfc | 379.65 | 5.66 | 67.1× |
| Gaussian quantile | 777.34 | 6.36 | 122.2× |

The largest absolute round-trip error rose from 1.11e-16 to 2.78e-16.
The sums of squares matched at 12 significant digits. These measurements
cover the C99 kernels only, excluding frontend and application overhead.

## Bounded kernel quantiles

Compile `tests/benchmarks/core/kernel-quantiles.c` with `cc -O2 -std=c99`
and link with `-lm`. The benchmark measures process CPU time for 65,536
midpoint probabilities per kernel, then checks strict ordering, symmetry
and the forward CDF. These are C99 kernel timings on Omega, excluding the
random generator and language adapters. The table gives median nanoseconds
per call across seven alternating runs of statistics `2aa0a73` and `3168f81`.

| Kernel | Before | After | Speedup |
| --- | ---: | ---: | ---: |
| Rectangular | 127.40 | 3.33 | 38.3× |
| Triangular | 342.45 | 2.82 | 121.4× |
| Parabolic | 352.16 | 13.73 | 25.6× |
| Quartic | 422.29 | 21.84 | 19.3× |
| Triweight | 497.06 | 21.71 | 22.9× |
| Cosine | 764.36 | 7.60 | 100.6× |

The largest absolute round-trip error was 2.22e-16 for both versions.
The direct checks also cover extreme tails, where a small probability
error can hide a large error in the sampled value. The reference values
at 2⁻⁵³ come from 180 bisections at 90 decimal digits of precision. For
parabolic, quartic and triweight, the reference CDF is the regularized
incomplete beta integral at `(x + 1) / 2` with equal parameters 2, 3 and 4
respectively.

## Check the current SDK

`npm run check:core` checks each package role and the six example source paths for
every library entry. It runs graph and direct checks, then builds current
ZX clients. It checks the source digests and saved reference output, without
rerunning Chromium or NumPy. A new workload needs a fresh reference capture.
The job flags increases above 20% in allocated objects, accounted bytes or
interpreted calls. On the same reported Linux CPU model it also flags a ZX
median above 1.35 times the recorded median plus 2 ms. Peak RSS is shown for
review. It varies across hosts and has no automatic threshold.

[The graph check](../../../tools/core_modules.py) reads manifests and literal
source references in the SDK module cohort. It excludes examples, tests,
benchmarks, generated declarations and vendored sources. Dynamic loads may
need manual review. Cycles and dependencies from core or the service
packages into adapters fail the check. The copy check compares complete C
function bodies across packages when at least one belongs to core. It ignores
comments, whitespace and the function name and requires at least 80 tokens.
It cannot identify every equivalent algorithm or detect all renamed variables.
