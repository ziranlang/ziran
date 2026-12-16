# Shared C99 checks and client benchmarks

The [core directory](../../../site/core.html) covers nine shared modules.
Open a module to see its direct check, a client comparison, its dependencies
and the packages that use it. The report describes a dated run. The
[compatibility inventories](../../coverage/README.md) measure public APIs separately.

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
`site/assets/core-results.json`. Update the descriptions in `scripts/site_core.py`
when a workload changes. Run `npm run site:core` to refresh the pages and sitemap.
Keep consumer links in sync with the [coverage generator](../../../scripts/site_coverage.py).

## Check the current SDK

`npm run check:core` runs the graph checks and direct checks, then builds current
ZX clients. It checks the source digests and saved reference output, without
rerunning Chromium or NumPy. A new workload needs a fresh reference capture.
The job flags increases above 20% in allocated objects, accounted bytes or
interpreted calls. On the same reported Linux CPU model it also flags a ZX
median above 1.35 times the recorded median plus 2 ms. Peak RSS is shown for
review. It varies across hosts and has no automatic threshold.

[The graph check](../../../tools/core_modules.py) reads manifests and literal
source references in the SDK module cohort. It excludes examples, tests,
benchmarks, generated declarations and vendored sources. Dynamic loads may
need manual review. Cycles and dependencies from core or its file and host
providers into adapters fail the check. The copy check compares complete C
function bodies across packages when at least one belongs to core. It ignores
comments, whitespace and the function name and requires at least 80 tokens.
It cannot identify every equivalent algorithm or detect all renamed variables.
