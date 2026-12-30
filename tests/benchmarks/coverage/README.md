# Coverage comparisons

## Native CUI behavior checks

Run `python3 -B tests/benchmarks/coverage/cui_native.py` from the SDK root with
ccache on PATH. Each run compiles and links the native probes, executes the CUI
engine and checks the reported case IDs against the cold run. The benchmark
uses a private cache and alternates three pairs with caching disabled or warm.
Preprocessing checks the current headers on each lookup. This includes the
icon list generated from the pinned inventory.

On Omega, the 756 checks took 8.142 s with an empty cache. Median time fell
from 7.820 s uncached to 0.870 s warm (8.99×). All seven runs reported identical
cases. These times exclude the ZX build and the Chromium binding checks.

## Browsing coverage reports

Run `node tests/benchmarks/coverage/explorer.mjs 10e69f0e0` from the SDK root.
The comparison uses the same Android report and Chromium process for both
scripts. It discards the first pair and times 20 alternating page turns with
the Passed result filter at 390 × 844. Each turn checks all 100 IDs and the
scroll position. The test also checks the full download against the original
shards, resets the filters and exercises TypeScript evidence at 1280 × 800.

On Omega with 99,518 Android entries, median time including layout fell from
28.20 ms to 11.55 ms (2.44×). This excludes painting. The click handler took
28.15 ms and 3.25 ms respectively. Browsing requested 12 of 15 shards, saving
3,623,807 uncompressed bytes until the full report was requested.

## Building the compiler for coverage

Run `python3 -B tests/benchmarks/coverage/site_compiler.py` with ccache on PATH.
The React DOM export check needs the SDK compiler. This measures seven of its
C files outside the language frontend archives, using the SDK build flags and
object builder. Each of three alternating pairs checks the object bytes and
dependency paths against the cold run. On Omega with ccache 4.11.2, the first
build took 1.458 s. Median time fell from 1.298 s uncached to 0.118 s warm
(10.99×), with 21 preprocessed hits. This excludes linking, coverage rendering,
the gallery builds and publication.

## Compiling gallery previews

Run `python3 -B tests/benchmarks/coverage/gallery.py` with `emcc` and `ccache`
on PATH. The benchmark compiles eight shared ZX runtime files and one tiny
variant into a relocatable WebAssembly object. Every build must reproduce the
uncached object and all nine dependency rules. Editing the variant header or
adding a higher-priority header must change the object and match a fresh compile.

On Omega with Emscripten 6.0.6 and ccache 4.11.2, the empty cache took 4.652 s.
Across three alternating pairs, median wall time was 4.539 s without caching
and 0.234 s with a warm cache (19.36×). Each header change reused eight
objects and rebuilt one. These timings exclude final linking, browser checks
and publication. Website builds on the same runner share a 512 MB repository
cache. Each lookup checks compiler contents and preprocesses current headers.

## Updating one language card

Run `python3 -B tests/benchmarks/coverage/catalog.py` from the SDK root. Each
sample checks that the measured card matches a rebuild of all ten language
cards and that every other card matches the saved catalog. These are median
CPU times on Omega over seven alternating pairs after warmup. They include
reading snapshots and rebuilding the catalog in memory. They exclude test
execution, formatting, writing pages and deployment.

| Suite | All languages (ms) | One suite (ms) | Speedup |
| --- | ---: | ---: | ---: |
| Go standard library | 296.941 | 4.537 | 65.45× |
| TypeScript | 307.218 | 43.373 | 7.08× |
| JavaScript | 330.728 | 102.588 | 3.22× |

## Grouping coverage by category

Run `node tests/benchmarks/coverage/categories.ts` from the SDK root. Each
measurement compares the serialized output to the original per-category scan.
Timings cover grouping alone, excluding file reads, test execution and output
validation. These are median elapsed times on Omega across seven alternating
pairs after warmup, using the checked-in inventories on 28 December 2026.

| Suite | Features | Categories | Scan (ms) | Single pass (ms) | Speedup |
| --- | ---: | ---: | ---: | ---: | ---: |
| JavaScript | 67,606 | 73 | 254.951 | 8.959 | 28.46× |
| Java | 57,073 | 60 | 205.489 | 6.858 | 29.96× |
| Python | 16,461 | 118 | 13.212 | 0.176 | 74.90× |
| PDF | 4,046 | 622 | 23.782 | 0.581 | 40.93× |
| TypeScript | 19,367 | 6 | 0.685 | 0.132 | 5.19× |

## Itertools and functools

Run all six frontend clients with CPython 3.13.5 as the reference. The group
uses the [coverage probes](../../coverage/pylibs/itertools.ts) directly. No
external Python packages are required. The [recorded results](itertools.json)
include process timings, peak memory, build times and output hashes. Each
client must match all 39 CPython values before timing begins.

```sh
python3 -B tests/benchmarks/coverage/run.py "$TMPDIR" --groups itertools --runs 6 --output "$TMPDIR/itertools.json"
```

## Collections

The [recorded collections comparison](collections.json) runs all 163 observations
from the [suite](../../coverage/pylibs/collections.ts). It compares 159 distinct
public names with CPython 3.13.5 on each
of six ZX clients. It exercises live parent mappings, stable sorting, string
wrappers, heap operations and bisection. The benchmark uses the current suite.

The BSD-3-Clause Python adapters share the existing mapping, iteration, string
and codec implementations. Python-specific character predicates, line endings,
translation and formatting are shared with NumPy through the
[Python string adapter](../../../modules/python-string/UNICODE.md). The reference
is CPython 3.13.5 under the PSF license. Unicode 15.1 tables supply categories
and case mappings. The tests sample argument combinations and error behavior.

```sh
python3 -B tests/benchmarks/coverage/run.py "$TMPDIR" --groups collections --runs 6 --output "$TMPDIR/collections.json"
```

## Argument parsing

The [argparse comparison](argparse.json) measures 81 observations across 79
public names. All six ZX frontends exercise the [same scenarios](../../coverage/pylibs/argparse.ts)
as CPython 3.13.5, including nested help sections, formatting, argument
exceptions and files. Each process starts in an empty working directory.

```sh
python3 -B tests/benchmarks/coverage/run.py "$TMPDIR" --groups argparse --runs 6 --output "$TMPDIR/argparse.json"
```

## Path handling

The [pathlib comparison](pathlib.json) runs 265 observations across 255 names from the
[coverage suite](../../coverage/pylibs/pathlib.ts) on each of six ZX frontends
and CPython 3.13.5. Each process gets an empty working directory. Creating and
removing that directory takes place outside the sample. The driver includes
lexical, metadata, link, traversal, text and binary I/O operations. CPython uses
the host filesystem and ZX uses its C library filesystem. These timings measure
the complete clients and cannot compare host filesystem throughput.

The lexical Windows cases exercise `PureWindowsPath` on Linux. Concrete
`WindowsPath` construction raises `UnsupportedOperation` here. The 66 members
requiring a concrete Windows filesystem remain untested.

```sh
python3 -B tests/benchmarks/coverage/run.py "$TMPDIR" --groups pathlib --runs 6 --output "$TMPDIR/pathlib.json"
```

## Python library timings

Each group below ran six alternating rounds on a shared Linux host. The table
shows the median of the six client ratios. A value above one means longer
elapsed time on ZX. Each client's denominator is the median of its paired
CPython runs. Process startup and output are included.

| Group | Observations per client | Median ZX / CPython |
|---|---:|---:|
| [Collections](collections.json) | 163 | 1.094 |
| [Argparse](argparse.json) | 81 | 0.528 |
| [Pathlib](pathlib.json) | 265 | 1.329 |

Individual clients vary. For collections the Python client on ZX took 77.365 ms
compared with 14.239 ms on CPython. The six-client median does not represent
Python-on-ZX performance by itself. Use the raw reports for per-client samples,
build times, peak memory and output digests.

## Date and time comparisons

[Measured results](results.md) compare portable ZX images with the original runtimes and libraries on Linux. The unit is one program in one host zone. A program can check many API members. TypeScript contributes 466 of the 554 comparisons, so use the individual group ratios when judging a particular library.

### Reproduce

Use the SDK root, its installed Node dependencies and the system prerequisites in [date coverage](../../coverage/dates/README.md). The Lua and TypeScript suites resolve their pinned reference engines through their existing coverage helpers. Use a temporary directory for the external libraries and new results.

```sh
refs=$(mktemp -d "$TMPDIR/date-oracles.XXXXXXXX")
npm install --prefix "$refs" --ignore-scripts --no-audit --no-fund date-fns@4.1.0 dayjs@1.11.13 luxon@3.6.1
python3 -m pip install --target "$refs" --no-deps pendulum==3.1.0 time-machine==3.6.0
bench=tests/benchmarks/coverage
python3 -B "$bench/run.py" "$refs" --output "$refs/all.json"
python3 -B "$bench/report.py" "$refs/all.json" > "$refs/results.md"
```

For a subset, add `--groups` followed by group names. The saved runs used `typescript`, `stdlib libraries packages lua recurrence`, `conversions zones` and `datetime` separately. Render them together with the following command.

```sh
python3 -B "$bench/report.py" "$bench/typescript.json" "$bench/programs.json" "$bench/conversions.json" "$bench/datetime.json"
```

### What runs

- `typescript` runs the Date, Intl and Temporal programs against JavaScript emitted by the reference TypeScript compiler and executed by Node.
- `packages` runs both JavaScript and TypeScript clients against the original npm packages in Node in UTC and America/New_York.
- `stdlib` and `libraries` run Python programs against CPython and the upstream dateutil and Pendulum packages. `zones` uses CPython zoneinfo and six instants per installed zone, in batches of up to 40 zones.
- `datetime` compares Python, TypeScript, JavaScript, Lua, C99 and Java clients of the portable Python module with one CPython driver. Each client emits 103 JSON results in this run.
- `lua` compares the four OS time programs with Lua 5.1.5. `recurrence` compares bounded expansion of the valid recurrence rules with dateutil.
- `conversions` gives the portable C99 calendar functions and the glibc, Java, Go, Rust Chrono and ICU programs identical input streams of 17 UTC timestamps. These are library comparisons across different implementations and input parsers.

This scope excludes static contracts, fixed expectations without a timed reference, device and browser checks, and unrelated coverage suites. It leaves the core performance budgets and coverage reports untouched.

## Interpreting the data

Each pair must produce matching nonempty output before timing. The ICU version line is checked separately. The datetime, itertools, collections and pathlib clients compare parsed JSON values with exact decimal equality. Every timed process must reproduce its own verified bytes. Failures cause a nonzero exit and are excluded from timing summaries.

The rounds alternate which engine runs first. Elapsed time includes launching the small [RSS helper](../modules/peak.c), process startup, imports, execution, output and exit. The compiler and reference build steps run outside the samples. The JSON records ZX build time and image bytes separately, plus versions, checkout revisions, compiler and runner hashes, elapsed samples and maximum peak RSS per engine. Each ratio divides the two medians for the same case. The median of those ratios can differ from the ratio of the group medians.

These short runs on a shared machine are sensitive to scheduling and filesystem caches. They measure fresh process latency. They cannot establish sustained throughput or isolate the cost of a single API call.

## Three.js member probes

Run from the SDK root with the current compiler, runner and native library built. Choose a coverage fixture and a destination for raw samples. The available fixtures are `audio`, `base`, `buffers`, `curves`, `loaders`, `materials`, `maths`, `motion`, `nodes`, `providers`, `sceneItems`, `shaderSources`, `solids`, `spatial`, `textures` and `views`.

```sh
node tests/benchmarks/coverage/three-members.ts buffers tests/benchmarks/coverage/three-buffers.json
```

Each run verifies the pinned r180 inventory, builds one ZX probe from the coverage fixture and compiles that image to native code. The `base` fixture compares constants and scene constructors using the same two output batches as the coverage run. Other fixtures run the same function with the upstream package and the portable implementation. Duplicate observation names across batches fail the run. One warmup and nine rotating rounds check every observation on each target. The runner rejects changes to the recorded inputs during measurement. Elapsed times include startup, output and exit, including TypeScript loading in Node. The focused results do not update catalog counts.

The `providers` reference starts a new private offline Chromium process for each sample. This includes browser startup, software rendering and shutdown. The `shaderSources` fixture checks the complete shader strings. Its timings include serialization and writing the entire source collection. Neither fixture measures sustained rendering speed.

### Three.js timings

The 16 fixtures cover the same 2,816 distinct names as the [measured report](../../../website/site/coverage/three.html).
Each name occurs in one fixture. Times are medians of nine runs in milliseconds.
The `providers` reference includes Chromium. All other references use Node.

| Fixture | Names | Node or Chromium (ms) | ZX (ms) | Native (ms) |
|---|---:|---:|---:|---:|
| [base](three-base.json) | 219 | 52.156 | 24.141 | 32.855 |
| [buffers](three-buffers.json) | 175 | 54.636 | 27.403 | 33.519 |
| [sceneItems](three-sceneItems.json) | 141 | 61.766 | 33.881 | 40.379 |
| [shaderSources](three-shaderSources.json) | 185 | 50.282 | 21.516 | 30.396 |
| [maths](three-maths.json) | 337 | 52.858 | 29.849 | 36.387 |
| [curves](three-curves.json) | 172 | 54.272 | 41.788 | 45.660 |
| [materials](three-materials.json) | 461 | 69.235 | 46.968 | 48.894 |
| [textures](three-textures.json) | 178 | 68.907 | 33.700 | 39.875 |
| [spatial](three-spatial.json) | 209 | 60.180 | 48.112 | 46.535 |
| [views](three-views.json) | 109 | 52.747 | 30.675 | 35.442 |
| [motion](three-motion.json) | 157 | 76.325 | 32.430 | 39.412 |
| [loaders](three-loaders.json) | 84 | 51.953 | 21.420 | 28.623 |
| [solids](three-solids.json) | 74 | 58.911 | 73.127 | 65.725 |
| [nodes](three-nodes.json) | 214 | 61.381 | 62.368 | 56.111 |
| [audio](three-audio.json) | 80 | 51.549 | 17.029 | 29.067 |
| [providers](three-providers.json) | 21 | 610.440 | 431.842 | 367.392 |

ZX took longer than the reference on `solids` and `nodes`. The native executable
also took longer on `solids`. The programs differ in their amount of work and the
engines differ in startup costs. These measurements do not estimate frame rates.

## Tkinter widget behavior

Run the pinned CPython 3.13.5 reference and the current ZX interpreter from the SDK root. The fixture uses a new Xvfb display and an isolated home directory for each process.

```sh
python3 tests/benchmarks/coverage/tkinter_behavior.py tests/benchmarks/coverage/tkinter.json
```

Each target completes a warmup and four timed runs in alternating order. The benchmark compares every named observation, including callback error output, and rejects duplicate or unknown names. Time includes display startup, Tk event loops, scheduled modal dialog responses, output and exit. Native execution and the separate C99 bindings are checked by `npm run coverage:tkinter`.

## Raylib and raygui

Run the [benchmark](raylib.ts) from the SDK root. It uses the [coverage
runner](../../coverage/raylib/run.ts) and its pinned upstream libraries,
private displays, audio provider and browser workers.

```sh
node tests/benchmarks/coverage/raylib.ts raylib tests/benchmarks/coverage/raylib.json
node tests/benchmarks/coverage/raylib.ts raygui tests/benchmarks/coverage/raygui.json
```

The initial comparison warms each target once. Each timed round rotates the
first target, so each target occupies each position once. The graphics and
control programs run on upstream Linux, ZX, portable JavaScript, packaged
Chromium and native C. Audio and three window programs require host services
and run on upstream Linux, ZX, Chromium and native C. Each timed run must
match the same upstream observations as the coverage run.

The medians measure a fresh process through exit, including output, host
setup, browser startup and the input driver's X11 drop helper where used.
They exclude builds of the programs being compared and validation of their
output. Compare times within a fixture. Different host startup costs make
these unsuitable as per-frame rates.

## MUI X Charts reference drawings

Run `node --experimental-transform-types tests/benchmarks/coverage/chart-references.mjs`
from the SDK root. This checks the installed MUI X Charts version and entry
hash, then compares every eligible fixed-size drawing in the same Chromium
process, grouped first and individually second. Each read stays inside its own
chart. Responsive charts, interactions and document-wide queries remain separate.

On Omega with MUI X Charts 9.20.0, one comparison took 6.771 s for 20 grouped
documents and 89.515 s for 470 individual documents (13.22×). The 470 result
arrays matched by case ID, with identical ordered SHA-256 digest
`99fcd332303816b7b53b31fa6a8422776c210795bd2648280dc62c25b6ed3325`.
This includes bundling and reading the reference. ZX compilation and execution
are measured separately from this benchmark.
