# Fixed source-language compilation baseline

26 December 2026 · Compiler `c0611a2` · Default C99 header guards enabled

Clean CLI medians ranged from 12.83 ms for JavaScript to 166.93 ms for Python. All 198 images matched their earlier SHA-256 values. The 2× and 10× columns are comparison budgets. This historical capture cannot isolate any individual optimization and is not a measurement of the latest compiler.

## Wall time in milliseconds

Cells show median / p95 across seven trials. The accepted 2× budget is half the unrounded clean median; the 10× stretch budget is one tenth. The first six rows cover console languages. JSX and TSX are syntax variants and HTML is a markup input.

| Entry | Clean | Warm | Semantic edit | 2× budget (ms) | 10× stretch (ms) |
|---|---:|---:|---:|---:|---:|
| C99 | 19.66 / 28.33 | 16.45 / 23.85 | 17.48 / 22.93 | 9.829 | 1.966 |
| Java | 22.83 / 35.85 | 19.12 / 37.04 | 16.79 / 26.99 | 11.414 | 2.283 |
| JavaScript | 12.83 / 73.06 | 13.64 / 34.04 | 14.86 / 29.74 | 6.415 | 1.283 |
| Lua | 53.09 / 81.64 | 56.83 / 93.58 | 56.53 / 101.03 | 26.546 | 5.309 |
| Python | 166.93 / 228.50 | 158.73 / 201.29 | 162.09 / 231.61 | 83.467 | 16.693 |
| TypeScript | 15.23 / 23.58 | 15.79 / 21.10 | 14.59 / 23.59 | 7.613 | 1.523 |
| JSX | 15.30 / 16.63 | 15.27 / 19.10 | 15.97 / 19.14 | 7.652 | 1.530 |
| TSX | 17.45 / 26.55 | 16.71 / 35.69 | 16.53 / 31.45 | 8.723 | 1.745 |
| HTML | 17.27 / 24.19 | 17.20 / 32.90 | 21.40 / 22.58 | 8.637 | 1.727 |

Only Python wrote files under the measured XDG cache (12,395 bytes). Warm means unchanged source. It does not establish a cache hit. JavaScript’s clean p95 of 73.06 ms is the maximum of seven observations and sensitive to a single delay.

## CPU time and memory

Each cell gives median user plus system CPU milliseconds / median largest-child peak RSS in MiB. Linux `wait4` measures the command including waited-for descendants. CPU includes CLI work beyond the compiler. The largest individual peak does not measure simultaneous memory use across processes. A forked command can inherit the measurement parent's RSS high-water floor; the repeated 20.86 MiB small-case values should not be read as isolated compiler allocation peaks. ZX bytes refer to the original input.

| Entry | Clean | Warm | Semantic edit | ZX bytes |
|---|---:|---:|---:|---:|
| C99 | 19.28 / 20.86 | 16.14 / 20.86 | 17.20 / 20.86 | 3,248 |
| Java | 22.51 / 20.86 | 18.87 / 20.86 | 16.53 / 20.86 | 14,636 |
| JavaScript | 12.64 / 20.86 | 12.88 / 20.86 | 14.50 / 20.86 | 4,196 |
| Lua | 52.54 / 36.17 | 56.53 / 36.12 | 56.26 / 36.09 | 96,772 |
| Python | 169.50 / 62.30 | 157.97 / 62.32 | 164.29 / 62.15 | 371,244 |
| TypeScript | 14.99 / 20.86 | 15.58 / 20.86 | 14.35 / 20.86 | 3,328 |
| JSX | 15.06 / 20.86 | 14.98 / 20.86 | 15.65 / 20.86 | 1,716 |
| TSX | 17.21 / 20.86 | 16.33 / 20.86 | 16.21 / 20.86 | 1,716 |
| HTML | 17.05 / 20.86 | 16.89 / 20.86 | 21.10 / 20.86 | 35,284 |

## Compiler phase self time in milliseconds

**Investigate Python encoding first.** Encoding took 67.02 ms of 160.07 ms (41.9%), ahead of C99 preprocessing at 24.01 ms and frontend parsing at 18.76 ms. The previous function counts alone could not establish this ranking. Measure the work inside encoding before narrowing dependency selection. Lua spent 12.98 ms preprocessing and 11.18 ms encoding. Encoding costs for a small TSX entry cannot predict those of the much larger Python image.

Each column comes from one separate instrumented build of the original entry with an empty XDG cache. These observations are excluded from the timed medians. The compiler clock covers a different interval from CLI wall time. Self time excludes nested phases. Adding all self times and unscoped time gives the exact elapsed time before rounding. A dash indicates no calls. Values below 0.0005 ms round to 0.000.

| Phase | C99 | Java | JavaScript | Lua | Python | TypeScript |
|---|---:|---:|---:|---:|---:|---:|
| source | 0.043 | 0.039 | 0.032 | 0.097 | 0.341 | 0.040 |
| setup | 0.090 | 0.106 | 0.075 | 0.061 | 0.059 | 0.063 |
| discovery | 0.057 | 0.172 | 0.081 | 0.461 | 4.765 | 0.086 |
| c99.lex | 0.330 | 0.437 | 0.367 | 1.528 | 1.416 | 0.308 |
| c99.preprocess | 6.641 | 5.311 | 4.828 | 12.985 | 24.013 | 5.313 |
| c99.parse | 3.130 | 2.960 | 2.731 | 8.862 | 15.482 | 3.119 |
| types | 0.097 | 0.514 | 0.160 | 0.074 | 4.965 | 0.183 |
| c99.prepare | 0.305 | 0.180 | 0.157 | 2.703 | 4.806 | 0.189 |
| c99.lower | 0.700 | 0.806 | 0.707 | 5.514 | 9.589 | 0.682 |
| descriptors | 0.013 | 0.032 | 0.016 | 0.059 | 0.056 | 0.016 |
| link | 0.153 | 0.269 | 0.208 | 0.839 | 2.187 | 0.198 |
| encode | 0.184 | 0.731 | 0.209 | 11.182 | 67.022 | 0.151 |
| publish | 0.097 | 0.131 | 0.077 | 0.151 | 0.170 | 0.101 |
| frontend.parse | — | 0.580 | 0.112 | — | 18.759 | 0.130 |
| frontend.check | — | 0.407 | 0.000 | — | 0.001 | 0.099 |
| frontend.lower | — | 0.415 | 0.135 | — | 4.780 | 0.134 |
| lua.lower | — | — | — | 0.099 | — | — |
| Unscoped | 1.823 | 1.530 | 1.033 | 1.485 | 1.660 | 1.035 |
| Elapsed | 13.664 | 14.617 | 10.927 | 46.101 | 160.071 | 11.847 |

| Phase | JSX | TSX | HTML |
|---|---:|---:|---:|
| source | 0.063 | 0.071 | 0.041 |
| setup | 0.063 | 0.082 | 0.065 |
| discovery | 0.035 | 0.049 | 0.091 |
| c99.lex | 0.317 | 0.331 | 0.329 |
| c99.preprocess | 3.987 | 6.460 | 5.120 |
| c99.parse | 2.743 | 3.094 | 3.101 |
| types | 0.140 | 0.137 | 0.134 |
| c99.prepare | 0.204 | 0.193 | 0.209 |
| c99.lower | 0.987 | 0.787 | 0.960 |
| descriptors | 0.017 | 0.018 | 0.018 |
| link | 0.233 | 0.203 | 0.476 |
| encode | 0.119 | 0.154 | 2.909 |
| publish | 0.137 | 0.111 | 0.138 |
| frontend.parse | 0.029 | 0.035 | 0.054 |
| frontend.check | 0.000 | 0.028 | 0.026 |
| frontend.lower | 0.074 | 0.034 | 0.037 |
| lua.lower | — | — | — |
| Unscoped | 1.464 | 1.893 | 1.399 |
| Elapsed | 10.612 | 13.682 | 15.107 |

## Module costs in the instrumented builds

The three largest named modules appear below with self milliseconds summed across phases. The last column covers timed records without a module, including encoding. It excludes unscoped time. The JSON retains every record.

| Entry | Largest | Second | Third | No module (ms) |
|---|---|---|---|---:|
| C99 | `parents.c` 5.303 | `main.c` 4.352 | `string-number.c` 1.906 | 0.281 |
| Java | `parents.c` 6.962 | `string-number.c` 2.732 | `main.java` 2.532 | 0.862 |
| JavaScript | `parents.c` 6.189 | `string-number.c` 2.601 | `main.js` 0.818 | 0.287 |
| Lua | `lua.c` 10.872 | `base.c` 5.591 | `parents.c` 4.139 | 11.333 |
| Python | `main.py` 35.913 | `dictionary.c` 7.650 | `strings.c` 6.204 | 67.192 |
| TypeScript | `parents.c` 6.525 | `string-number.c` 3.087 | `main.ts` 0.948 | 0.252 |
| JSX | `parents.c` 6.018 | `string-number.c` 2.220 | `main.jsx` 0.654 | 0.256 |
| TSX | `parents.c` 7.814 | `string-number.c` 3.053 | `main.tsx` 0.657 | 0.265 |
| HTML | `parents.c` 6.749 | `string-number.c` 2.971 | `main.html` 0.941 | 3.047 |

## Profiled sources

All entries included `modules/javascript/parents.c` and `modules/javascript/string-number.c`. The following entries included additional files under `modules/`.

- Lua also included `lua/base.c`, `lua/location.c`, `lua/lua.c`, `lua/number_format.c`, `lua/number_parse.c`, `lua/state.c`, `lua/text.c`.

- Python also included `javascript/object.c`, `javascript/operands.c`, `javascript/operators.c`, `javascript/reflect.c`, `javascript/regexp-pattern.c`, `javascript/regexp.c`, `python/dictionary.c`, `python/exception_registry.c`, `python/floats.c`, `python/printable.c`, `python/string_methods.c`, `python/strings.c`, `python/system.c`.

## Coverage

`src/compiler/semantics/binding/modules.c` dispatches C99 and Lua separately, then selects HTML, Java, Python or the shared JavaScript and TypeScript parser. `src/compiler/driver/web/html.c` lowers HTML elements into JSX nodes. JSX and TSX exercise markup syntax in the shared parser. File suffixes such as `.mjs` and `.htm` do not add languages. The CSS branch creates a resource import. JSON supplies data, and `.zx` loads compiled code.

Each console entry defines 32 functions and calls them in sequence, adding 1 through 32 to the starting value. Changing 7 to 8 changes the expected result from 535 to 536. The markup entries contain 32 divs with labels that change from “Normal” to “Edited”. Compare costs within each workload. Syntax, library dependencies, lowering and image sizes differ even when answers agree. These small cases include CLI startup and give no general language ranking or large-project throughput estimate.

## Measurement method

For each entry and repetition, start with an empty task-owned `XDG_CACHE_HOME`, rebuild unchanged, then change the on-disk source at the same path and rebuild again. Each build writes a new image. This order measures the first edit after an unchanged rebuild. The next repetition gets its own empty cache. Entry order rotates. The host compiler is already built and kernel file caches stay warm. A separate unscored build collects compiler timings and counters. Timed builds disable profiling.

Wall time covers launching `timeout 180 ./ziran build ENTRY --target zx -o OUTPUT` through child exit. `wait4` gives user plus system CPU time and the largest child peak RSS. The table uses medians and nearest-rank wall p95. With seven samples p95 is the maximum, sensitive to isolated delays. Source generation, hashing, inspection and execution are outside the timer.

The harness checks every image with `inspect`, requires identical SHA-256 for unchanged builds and a distinct repeatable hash for the edit. It runs each distinct console image through `./ziran run` and builds and executes a native binary from those same bytes. For markup it checks the ZX01 text table for all expected labels and absence of their previous counterparts. This does not verify rendered pixels.

## Capture identity and reproduction

The host was `Linux-7.2.12+deb13-amd64-x86_64-with-glibc2.41`. The SDK checkout started at `a4ab09dd69064b2407e4d0d212703e10aea13bc0` with compiler `c0611a27c178010d48396cc1d3c89c91ff066f45`. The SDK recorded that compiler pin in `201cf94e2`. The previous `languages.json` used a different binary with experimental syntax caching disabled. This capture uses the committed compiler with that experiment removed.

- Compiler SHA-256 `5c0b7370eb2f3497f2f94749d3b6a163c67bf4d4d69b539f74a301f82fc68cb3`
- Launcher SHA-256 `d7a65cbe25fea2617851a92120c6cfef68d8524ca6ab1e0c64df3c9d2ba4a440`
- Harness SHA-256 `cd49eaee5126fd3921c9c1d0710e97843b96f537a5a2418202972514170b3d2b`

[Benchmark files](https://git.waozi.xyz/ziran/ziran/src/commit/05b082100838b5b5281238f745bb13bc3b8149eb/tests/benchmarks/platform-runners/compiler-speed-analysis) include `languages-final.json` with entry texts, raw samples, source and image hashes, checks and full `profile.report.records` for each case. `$SCRATCH` denotes the removed temporary directory. The compiler binary was checked after every source build and the source manifest was checked again after verification. All 12 console versions passed ZX and native execution. Each of the six markup versions passed 32 label checks.

To repeat from the SDK root with the host compiler built, choose a fresh destination.

```sh
d=tests/benchmarks/platform-runners/compiler-speed-analysis
python3 "$d/measure-languages.py" "$d/languages-repeat.json"
```
