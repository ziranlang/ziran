# C99 compiler comparison

Recorded 28 December 2026 on Omega, AMD Ryzen 9 9950X, Linux x86-64. GCC 14.2.0, Clang 19.1.7, TCC 0.9.27 and FTLC 0.5.0 came from PATH. The SDK checkout started at `95e0f2eb0`, compiler `8f4c86f` with local Java locale edits, specification `81c4284`. The existing host driver and runner are identified by digest. The checkout moved during the study. The runner SHA-256 before and after was `187543074ab5161b2be6f461e1b26f7f993daac2b09533740a53f5c5917906f0`.

## Reproduce

From the SDK root with the host, runner and independent ZX reader already built, use new output names. Set the logical CPU numbers to two available cores. The first invocation builds a portable compiler from the SDK input list. Keep the temporary directory for the memory and self-compilation measurements.

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
d=$(mktemp -d "$TMPDIR/compare-XXXXXX")
taskset -c 20 python3 -B "$b/compare.py" "$d/omega.json" "$d"
taskset -c 24 python3 -B "$b/native.py" "$d/native.json"
taskset -c 24 python3 -B "$b/memory.py" "$d/compiler.zx" "$d/memory.json"
ZIRAN_ROOT=$PWD ZIRAN_COMPILER_PROFILE=0 XDG_CACHE_HOME="$d" taskset -c 20 python3 -B -c 'import os, pathlib, runpy, sys; m=runpy.run_path(sys.argv[1]); m["bootstrap"](pathlib.Path(os.environ["XDG_CACHE_HOME"]), os.environ, True)' "$b/compare.py"
```

## Reading the samples

- `omega.json` holds nine rotated rounds for each source. `Ziran` runs the checkout driver and `Ziran ZX` runs the same driver with `run compiler.zx --`. Each produces a portable image. Other compilers produce Linux programs. Unsuffixed GCC, Clang and FTLC use `-O0`. TCC uses its default. The suffix O2 indicates `-O2`. FTLC uses one job. All timed binaries start in new processes. Wall time is measured with a monotonic clock and CPU time includes user and system time from wait4. The headline aggregate is the geometric mean of the four per-input wall medians. No outliers were dropped.
- `native.json` uses Ziran's native target and Clang. All cases share one initially empty SDK cache. The first sample for each source is shown separately. The next five use new output names with reuse allowed. Compare these figures separately from the main uncached series.
- `memory.json` reports three Linux wait4 peak RSS observations per compiler and source from a standalone C launcher. Use these for memory comparisons. RSS fields in the Python timing logs can include the launcher's inherited resident memory floor. RSS is a process peak, not a concurrent process tree total.
- `omega.json` includes the first portable compiler build under `bootstrap`. `rebuild.json` records the portable compiler building itself. Both use the SDK bootstrap source list. Timings exclude the independent reader and digest comparison.
- The fixture, loop and call chain check stdout and successful exit on every timed run. All main ZX artifacts are checked with the standalone specification reader and matched by SHA-256 per workload. The unmodified ZX wire checker is build-only across all tools because the ZX command-line pilot returned usage instead of checking its input. Native artifact hashes need not be equal across different toolchains.
- This shared-host observation includes CPU contention, warm filesystem caches and some overlap of the auxiliary probes with the main series. No incremental editing or sustained throughput claims follow from these short-lived commands.

During the separate guest rebuild, the checkout host executable was replaced after launch. The check at 22:45:58 UTC still showed the original `1e53b1f7832f` hash. The post-run hash is labeled `host_at_end` in `rebuild.json`. The two compiler images were independently read and compared byte for byte. The auxiliary rebuild did not overlap the main timing matrix. The historical native compiler numbers on PDF page 5 are from the separate local 27 December report `ftlc-gcc-clang-benchmarks.pdf` and do not enter any aggregate.

## Compiler follow-up

`optimization.json` records the 28 December isolated comparison against compiler `8f4c86f` with the same local Java edits. The candidate became `31ce9c9`. Two Clang 19 `-O2` hosts shared a relocatable object built from unchanged translation units. On CPU 23, `paired` rotates the original (`base`), revised (`exact`) and FTLC tools for 30 builds per input. `tokens` is a separate exploratory measurement with additional lexer storage changes excluded from the commit. Time in milliseconds includes process startup. Each build removed the preceding output image. All Ziran images matched the original bytes. The concurrent 63-file compiler check used a separate CPU.

`guest` rotates original and revised portable images on CPU 20 in four rounds using the revised host. The image versions were built before the separate `e0913c3` stdio change. The timed guest inputs include that header change. Each output was compared against fresh native reference bytes (`*-ref.zx`), checked with the independent reader and run when the case had expected output. `rebuild` compares native and an intermediate portable compiler building the same unmodified 63 source inputs. `digests` identifies the tested binaries and images. Timing differences between runs on a busy shared machine can exceed differences between compilers.

`checkout.json` measures the actual FTLC-built checkout compiler against FTLC and the earlier Clang-built reference using the same current headers, on CPU 20 with 12 rounds. This also changes the host toolchain, so use `paired` to isolate the compiler change. To repeat with the current compiler and the installed FTLC, run the following from the SDK root. Optionally pass `--reference` with a previously built compiler and `--guest` with a portable compiler image. Both the binary and the image must be compatible with this checkout. Keep the result outside existing sample files.

```sh
taskset -c 20 python3 -B tests/benchmarks/platform-runners/compiler-comparison/paired.py "$TMPDIR/new-paired.json" --rounds 12
```

`host-toolchains.json` compares two hosts with the same compiler change. Here `reference` is the Clang-built `exact` host and `Ziran` is the checkout's FTLC-built host. Both read the current SDK headers on CPU 20. Across 30 rotated rounds the geometric means were 9.43 ms and 10.96 ms respectively. FTLC compiled the same C inputs into native executables in 5.86 ms. This run reinforces that the earlier near-tie depends on host conditions.

## Revised five-compiler comparison

`revised.json` contains 30 rounds per input for all five native tools after the change. The checkout driver emits ZX. The other tools emit Linux executables. On CPU 20 the geometric means of the four build medians were TCC 2.08 ms, FTLC 3.36 ms, Ziran 7.41 ms, GCC 27.99 ms and Clang 38.57 ms. The revised driver took 2.20 times as long as FTLC under this load. Compare tools within a run. The older nine-round measurements used different headers and machine load.

`startup.json` measures the current portable image on CPU 20 in nine rotations. The no-argument probe checks for the usage diagnostic and includes error reporting, so it only approximates launch overhead. The other probes build an empty main with and without `stdio.h`, independently check each image and run it outside the timed interval. Medians were 625 ms for usage, 687 ms for minimal C and 822 ms with the header. The full bootstrap ran on CPU 23 at the same time.

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
taskset -c 20 python3 -B "$b/paired.py" "$TMPDIR/new-revised.json" --all-hosts --rounds 30
taskset -c 20 python3 -B "$b/startup.py" "$d/compiler.zx" "$TMPDIR/new-startup.json"
```

`loop-profile.json` reports work counts and exclusive times for one separate profiled loop build using `ZIRAN_COMPILER_PROFILE=1`. It excludes module paths. C preprocessing emitted 33,409 tokens, including the contents pulled in by `<stdio.h>`. The compiler already filters macro lookups by prefix. The change applies the same idea of deferring unnecessary work at module discovery, where unused declarations previously brought in prototype builders. See [FTLC preprocessing at 48c7655](https://github.com/rysana-os/ftlc/blob/48c7655ab593d9dcc4db158b709341d89e688f54/src/front/preprocess.cpp#L46-L131). The source review and the installed FTLC 0.5.0 benchmark are separate.

## C token reuse and eight workloads

`token-reuse.json` preserves all 14 timing runs for compiler `762732c`. Each entry uses the `paired.py` format. The main inputs are the C frontend fixture, loop, 128 functions and wire checker. The additional inputs are Hello World, the specification metadata test and sequential calls to 512 and 2,048 functions. The generated programs keep call depth constant. Every timed command starts a fresh process and writes a new output. Tools rotate each round. Ziran emits portable ZX and the other compilers emit Linux executables. The reader, output comparison and execution checks run outside the timer. Only the wire checker skips execution.

The following figures are geometric means of per-input wall medians, in milliseconds. Compare within each row. Runs took place on shared Omega with warm filesystem caches and varying contention. `cpu` lists the allowed logical CPUs. `load` and `load_end` record machine load. No samples were removed.

| Runs | Rounds per input | Ziran | Reference | FTLC |
| --- | ---: | ---: | ---: | ---: |
| `rebuilt-main` and `rebuilt-additional` | 30 | 16.89 | 14.89 | 17.28 |
| `sdk-main` and `sdk-additional` | 30 | 16.26 | 14.32 | 19.16 |
| `final-main` and `final-additional` | 30 | 11.66 | 12.51 | 13.46 |
| `host-1`, `host-10`, `host-29` pooled, main only | 90 | 8.00 | 8.60 | 10.45 |

- `rebuilt-*`, `sdk-*` and `first` use the FTLC-built checkout and compare against the revised static Clang host. `first` is an earlier checkout probe. The SDK was under concurrent development, including Java frontend edits. Check `sha256` for the exact binaries. Ziran led on five of eight inputs in `rebuilt-*`. The 2.3% aggregate gap is small compared with variation across runs.
- `final-*`, `host-*`, `pair`, `scheduled` and `add` compare revised and previous (`31ce9c9`) static Clang `-O2` hosts built on Alpha with common objects shared. The eight-input paired reduction was 6.8%. The three pinned `host-*` runs also measured TCC (2.38 ms), GCC (32.99 ms) and Clang (47.66 ms). Pool all 90 observations per tool and input before taking medians. `pair` and `scheduled` are extra main runs and `add` covers the additional inputs.
- `guest` compares the revised static host with the portable compiler it built. Over three rounds per main input the portable compiler took 1,646.62 ms versus 15.17 ms for its host. This short diagnostic includes loading and executing the compiler image. It cannot isolate the token change. See `startup.json` for an earlier breakdown. The launcher decodes the image for provider discovery before the runner loads it for execution.

Repeat the two eight-input halves from the SDK root. Add `--host PATH` for another host, `--reference PATH` for a second compatible compiler or `--all-hosts` for all five tools. To reproduce pinned runs, prefix each command with `taskset -c N` using an available logical CPU.

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
python3 -B "$b/paired.py" "$TMPDIR/main-new.json" --rounds 30
python3 -B "$b/paired.py" "$TMPDIR/add-new.json" --rounds 30 --additional
```

## Repeat launches of the portable compiler

`discovery.json` measures Linux provider discovery with compiler `e666178` and runtime `44b0975` on Omega. The launcher fully decodes an image of at least 256 KiB on the first run. It records successful validation against the exact contents and executable identity. A repeat launch reads headers, initializers and the bodies containing host bindings or builtins. The runner keeps its own checks. Smaller images still use the full path.

`controlled` includes ten pairs each for an empty C main and the same main with `stdio.h`. The respective medians fell from 914.24 to 381.58 ms and from 1,258.89 to 706.62 ms. `suite` uses four pairs each on those two inputs plus the four original workloads. The geometric mean of the six medians fell from 2,351.43 to 1,336.93 ms (43.1%). Both runs used CPU 1. They shared the machine with other jobs including a bootstrap on CPU 23. The four-pair series is a short observation under variable load. `build` identifies the separate native build of the portable compiler used for `suite`.

Each input has one untimed warm-up. Full and repeat launch order alternates by round. The full path removes only the driver's own validation marker in a private temporary app root. Both paths keep runner verification and provider libraries warm. Each new process compiles into a fresh output. The independent reader, digest comparison against native Ziran and execution checks are outside the timer. The wire checker is compile-only. Both series check host, runner and guest digests at the end. A preliminary run failed that check during a concurrent rebuild and was excluded.

`before` and `after` retain earlier nine-round `startup.py` measurements on CPU 10 with the same guest and different hosts, before the final digest reuse change. Compare within the paired series to separate the effect of selective discovery from host differences. To repeat with a freshly built portable image in `$d/compiler.zx`, use the following commands from the SDK root.

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
taskset -c 1 python3 -B "$b/discovery.py" "$d/compiler.zx" "$d/controlled.json" --startup-only --rounds 10
taskset -c 1 python3 -B "$b/discovery.py" "$d/compiler.zx" "$d/suite.json" --rounds 4
```

## Verified function index and C literal lookup

`indexed-launch.json` records six rounds on Omega, CPU 9, with the provider index in `e41ce75` and runner `f8fdd57`. Each timed process compiled a fresh output. The first launch includes image validation. Later launches can use an index of functions with host references. The launcher's validation record includes the reader identity and an integrity check over the image key and index. It stores no compiler output. The ZX and native tools produce different formats. The checker case measures compilation only.

`paired.py --literals` generates equal-length strings with embedded zeros. A failing program exits nonzero if any row has the wrong number, terminator or byte after the terminator. `--reference-guest` runs an earlier portable compiler through the same native host. The harness checks every ZX image with the independent reader, requires the current guest and host to emit identical bytes and executes all literal tests outside the timer. An older code generator can produce a different layout only for tests with checked execution. Its output must be byte-identical across rounds. A change to the host, runner or either portable compiler during a run invalidates it.

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B "$b/paired.py" "$TMPDIR/literal-index.json" \
  --literals --all-hosts --guest "$new" --reference-guest "$old" --rounds 7
```

`literal-index.json` compares the portable compiler before `9a707a4` and after `87af02d` with one driver and runner on CPU 9. The seven rounds rotated tool order and included first launches. Automatic native compilation was disabled. Other frontends changed between builds, including PascalScript, so these results measure the combined revision change. Shared machine load varied.

| Strings | Earlier ZX median (ms) | New ZX median (ms) | FTLC median (ms) |
| ---: | ---: | ---: | ---: |
| 256 | 370.14 | 288.32 | 12.53 |
| 1,024 | 808.91 | 385.23 | 14.37 |
| 4,096 | 4,501.38 | 1,015.55 | 18.22 |

At 4,096 strings, elapsed time improved by 4.43× and remained 55.7× FTLC's time. Median CPU time fell from 4,498.43 ms to 1,011.79 ms. FTLC used 17.96 ms.

## String pointer tables

`string-relocation.json` uses the seven-round command above with `literal-index.json`'s newer guest as the reference. Both images run under the same updated Linux driver (`c0bf933`, `a949211`). The new guest includes `3ea1497`. Other language frontends changed too. The compiler emits a loop that relocates string pointers after loading the table. Its static C initialization code fell from 693,781 to 342,413 instructions. This counts instructions in the image, not executed instructions.

| Strings | Earlier ZX median (ms) | New ZX median (ms) | FTLC median (ms) |
| ---: | ---: | ---: | ---: |
| 256 | 258.56 | 192.30 | 31.41 |
| 1,024 | 440.98 | 243.47 | 27.34 |
| 4,096 | 1,280.32 | 343.69 | 35.66 |

At 4,096 strings this is a 3.73× speedup. ZX still took 9.64× FTLC's elapsed time. Median CPU times were 1,233.92, 343.02 and 35.32 ms respectively. FTLC timing varied substantially between runs. Compare within each run and avoid multiplying speedups across runs. Each compiler starts a new process. Provider libraries and verified-image records can be warm. No timed build reuses a compiled output.

## Static object lookup

`static-lookup.json` compares portable builds before and after `5176e85` on one Linux runner. Reproduce with `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py results.json --statics --guest NEW/compiler.zx --reference-guest OLD/compiler.zx --all-hosts --rounds 7`. The programs read both elements of each array and check the sum. Half the arrays have file scope and half have block scope. Every output ran successfully. Earlier and new ZX images of each program were byte-identical.

| Arrays | Earlier ZX median (ms) | New ZX median (ms) | FTLC median (ms) |
| ---: | ---: | ---: | ---: |
| 128 | 410.45 | 460.59 | 21.61 |
| 512 | 672.53 | 618.36 | 21.58 |
| 2,048 | 1,826.88 | 1,603.29 | 14.75 |

Direct lookup removed two repeated list scans. The largest build took 12.2% less time and still took 108.7 times as long as FTLC. The smallest took 12.2% longer. The machine was busy and FTLC also varied substantially. These results apply only to these workloads.

## Signed integer tables

Run `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py results.json --signed --guest NEW/compiler.zx --reference-guest OLD/compiler.zx --all-hosts --rounds 7`. Each executable checks every integer against its expected value. The final eighth of each table starts at zero and descends into negative values. The reference includes `4e9d91c` and the newer compiler includes `67efded`. Other frontends changed between compiler builds. Both ran with the same driver and runner.

| Entries | Earlier ZX median (ms) | New ZX median (ms) | FTLC median (ms) |
| ---: | ---: | ---: | ---: |
| 256 | 182.29 | 127.42 | 1.72 |
| 4,096 | 544.80 | 158.13 | 1.81 |
| 32,768 | 3,274.64 | 370.59 | 3.82 |

At 32,768 entries the portable compiler improved by 8.84× and took 97.0 times as long as FTLC. The compiler image shrank from 17,888,344 to 16,336,184 bytes. Across all `__c_init` functions the instruction count fell from 310,448 to 98,860.

## Lexer follow-up

`lexer.json` uses `--additional --all-hosts --rounds 7` with the signed-table guest as the reference and a new guest including `edec34e`. Go sources also changed. Each pair of portable compilers generated byte-identical images, and every program ran and passed its output check. All columns show median elapsed milliseconds on CPU 9 with automatic native code generation off.

| Source | Earlier ZX | New ZX | Host | FTLC | TCC | Clang | GCC |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 515.05 | 502.15 | 16.53 | 3.59 | 1.70 | 42.86 | 19.00 |
| Metadata | 334.70 | 340.66 | 8.19 | 11.55 | 2.72 | 42.64 | 29.37 |
| 512 calls | 559.63 | 516.65 | 8.88 | 16.72 | 2.07 | 64.86 | 121.44 |
| 2,048 calls | 1,271.77 | 1,255.02 | 24.32 | 15.21 | 3.28 | 132.37 | 279.20 |

The largest reduction was 7.7% on 512 calls. Metadata took 1.8% longer. The change alone does not explain the much larger cost of running the portable compiler.

### Self-hosting verification for the lexer benchmark

On 28 December 2026, `python3 -B src/compiler/tools/bootstrap.py` passed on Omega from the SDK root. The native compiler built stage one from 67 source files. Stage one built stage two, and stage two built stage three. All three images were 16,352,704 bytes with SHA-256 `7fb750b174dcc75424701d18e6b7329f3b0dbae0b65c211843c0437af829f4b6`, matching the guest in `lexer.json`. Each passed `zx01-check`. Stage three and the host also produced identical images for a separate floating-point smoke test, which ran successfully. The compiler checkout was at `edec34e` with local Java locale edits. The tracked bootstrap inputs stayed stable across all stages. This verifies the tested working tree. It does not establish speed parity with FTLC.

## Indexed provider discovery

`indexed-load.json` contains paired process CPU times on CPU 9. The harness reads one compiler image, derives the provider index from a full decode, then alternates which loader runs first. Round zero warms both paths. Timing includes metadata loading and decoding indexed functions. It excludes file I/O, digest calculation, index construction, disposal and checks. Every iteration compares the ordered provider names and builtin IDs in every function against the full decode. The two loaders decoded 189 and 122 functions, respectively, saving 252 instructions. The timing ranges overlap substantially. The independent `startup.py` wall times in `startup` include the launcher and guest, with automatic native compilation disabled. They have no paired baseline.

```sh
make -C zx-runtime -j1 SPEC=../spec/zx-spec build/libzx.a
cc -O2 -std=c11 -DZX_PORTABLE -Izx-runtime/src -Ispec/zx-spec/src -D_DEFAULT_SOURCE "$b/indexed-load.c" zx-runtime/src/zx/context.c zx-runtime/build/libzx.a -lm -o "$d/indexed-load"
taskset -c 9 "$d/indexed-load" "$d/compiler.zx"
ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B "$b/startup.py" "$d/compiler.zx" "$d/startup.json"
```

## Per-function jump tokens

The earlier compiler allocated a unique array for every C activation when the program included `setjmp`. The revised compiler allocates one only when the function saves a context. Calls in between still propagate a pending jump. Both images include the earlier graph writer and SDK `memcmp` optimizations. Other frontend work was in progress in the shared checkout, so these are observations of the two identified images. The guest hashes in `jump-heap.json` identify the same pair used across the four `jump-*.json` timing logs.

`heap.py` measures the 2,048-call program separately, with fresh output and an independent reader and execution check. Cumulative allocation counts dropped from 7,774,767 to 12,306. Heap accounting excludes untracked native memory and does not measure peak RSS. Five rotating rounds per workload showed median elapsed reductions of 5–8% across the four builds. Shared system load varied. Each workload verifies compiler and runner hashes independently so a concurrent SDK rebuild invalidates only the affected run. Use separate output paths for each invocation.

```sh
taskset -c 9 python3 -B "$b/heap.py" "$earlier" "$current" "$d/jump-heap.json"
for label in calls-2048 calls-512 metadata hello; do
  ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B "$b/paired.py" "$d/jump-$label.json" --additional --case "$label" --guest "$current" --reference-guest "$earlier" --all-hosts --rounds 5
done
```

## Scalar predicates

`predicate-*.json` compares the preceding jump-token image with an image including `cfeced0` and `e7e1f8a`. Repeat the jump-token commands with this pair and new output paths. `heap.py` now counts interpreted and compiled function entries from the same untimed execution. The 2,048-call workload dropped from 8,206,703 to 7,213,452 interpreted calls (12.1%). Neither run entered compiled code. The independent reader accepted both outputs and their bytes and execution results agreed.

The machine was heavily loaded during this series. Compare medians within each row and inspect the individual wall and CPU samples. Host and runner digests are checked per workload. The images also include concurrent frontend work. The call reduction is measurable, but elapsed time did not improve consistently. This series does not establish FTLC parity.

Concurrent host replacements invalidated two 2,048-call attempts. For that row and future runs, `paired.py` opens the Linux host once and executes the same inode through `/proc` throughout the comparison. The final digest check still covers the actual executable, runner and guest images. `host_at_end` identifies the SDK path at exit. A replacement can cause additional runner freshness checks, so inspect raw samples before attributing elapsed differences to the compiler. The other three rows used the original path-based checks.

## Parser lookahead and operator tables

`precedence.json` holds five rotating rounds on CPU 9 using `paired.py --additional --all-hosts --rounds 5` with both guest options and `ZIRAN_HOT_CODE=0`. `2ef3232` removes speculative type checks on ordinary operands and indexes operator precedence and declaration keywords. Both guests used the same runner with `21f0b65` for the timed comparison. This measures the two compiler images, including intervening changes to other frontends. It does not isolate the runtime optimization. The host inode was pinned for the full run. The checkout path changed, which may add runner freshness checks. Other jobs shared this machine. The native driver emitted ZX and the other four native tools emitted Linux executables.

`precedence-heap.json` is a separate profile using the preceding runner. The portable images are the same pair as in the timing log. Interpreted calls on the 2,048-call input fell from 7,213,452 to 7,026,560. Three median guest build times fell and the 512-call median rose. Every guest and host result matched per workload. Independent reading and execution checks ran outside the timings.

## Batched C syntax nodes

`headers.json` uses the same five-round procedure as `precedence.json`. Its earlier image is the previous candidate. The new one includes `5e8b252` and intervening changes in other frontends. The C parser now draws expressions and statements from batches of zeroed arena storage. On CPU 9 the portable median fell for Hello, metadata and 512 calls. It rose from 1,062 to 1,089 ms for 2,048 calls. The native Ziran driver emitted ZX, while FTLC, TCC, Clang and GCC produced Linux executables. These are end-to-end comparisons on a shared machine.

`headers-heap.json` used the same two guests and runner with a newer host executable. The 2,048-call profile recorded 6,885,887 interpreted calls, down from 7,026,560. Accounted heap bytes grew by 23,308. Both outputs matched and ran correctly. Fewer interpreter calls did not consistently translate into shorter builds.

## Rejected cross-unit guard experiment

`guard.json` and `guard-heap.json` compare the batched parser with `4e388aa`, which remembered peer static addresses in private module slots. This experiment is **removed**. The extra checks increased compiler image size from 16,509,636 to 17,227,956 bytes including concurrent frontend changes. The number of interpreted calls fell by 327,034 on the largest input, but all four median wall times rose. Median CPU time for 2,048 calls rose from 1,051 to 1,194 ms. Timings use the same five-round procedure as above. The first-use and mutation tests for direct calls, function pointers and shared data remain in `test_c99_units.py`.

## Linux runner builtin discovery

`a1b2898` and `15affbf` limit repeated builtin scans to the deferred functions which contained a builtin in a checked scan. Imports and already decoded initializers still receive a complete visit. Each called body still goes through first-use validation. `zx-runner/tests/binding_index.c` compared 196 ordered visits across initial, repeated and shortened-index launches. Of 5,796 functions, 121 deferred functions required another scan. No build output is reused.

`binding-reader.json` measures just loading the `headers.json` guest. In 31 alternating pairs on CPU 9, median process CPU time was 30.689 ms with a full builtin scan and 19.425 ms with its index. The median paired saving was 9.813 ms. All 31 pairs improved. The reader benchmark includes mapping, image hashing, header loading and binding visits. It excludes disposal and guest execution. An independent bootstrap was running concurrently.

`bindings.json` and `bindings-repeat.json` measure whole builds with 15 and 31 alternating pairs on the same shared machine. `discovery.py --runner-bindings` removes only the runner builtin index before full scans. Every build creates a fresh image, checks its bytes against native Ziran, uses the independent reader and executes the result. Automatic native compilation was disabled. A driver replacement invalidated an intermediate run. The 31-pair repeat pinned its driver throughout, and the SDK path was replaced. The 31-pair median paired CPU savings were 3.416 ms for minimal C and 6.638 ms with stdio. Wall medians were mixed across runs. This isolates a reader improvement without establishing faster builds overall.

From the SDK root after `make -j1 runner-portable build/ziran-run build/ziran-compile`, use a fresh private `$d` under `$TMPDIR` containing the portable compiler image.

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
cc -std=gnu11 -O2 -Wall -Wextra -Werror -Isrc "$b/binding-reader.c" src/zx/load.c src/zx/verified.c src/zx/context.c build/libzx.a -lm -o "$d/reader"
ZIRAN_APPS_ROOT="$d/reader-apps" taskset -c 9 "$d/reader" "$d/compiler.zx"
ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B "$b/discovery.py" "$d/compiler.zx" "$d/bindings.json" --runner-bindings --startup-only --rounds 31
```

## ZX block arguments and image checks

`blocks.json` compares the earlier batched parser with a compiler that includes `84bc4a3` and `4861bd6` plus intervening frontend edits. The encoder retains an ordered list of possible block arguments and the image reader calls a diagnostic helper only after a condition fails. Both readers rejected 161 malformed vectors. The binding test matched 196 ordered visits across 5,814 functions.

`paired.py --additional --all-hosts --rounds 5` used CPU 9 with automatic native compilation disabled. All four ZX outputs matched across the two guests and native compiler. The same host and runner hashes appear in `blocks-heap.json`. On 2,048 calls the portable compiler made 477,789 fewer interpreted calls (6.9%) and accounted for 57,614 more heap bytes. The median fell from 1,050.0 to 1,043.7 ms compared with 19.5 ms for FTLC. Metadata improved, while Hello and 512 calls regressed. These results show no consistent elapsed-time gain. Each process produced new output. Ziran emits ZX and the C toolchains emit Linux executables.

## Shared encoder storage

`tables.json` and `tables-heap.json` repeat the block argument procedure with the preceding guest and a new image containing `c89ff6c` alongside concurrent frontend changes. Lowering and final cleanup share one buffer. Cleanup resets its tables even when the buffer contains arbitrary old data. The graph fixture ran under AddressSanitizer and UndefinedBehaviorSanitizer with the scratch space prefilled with `0xff`.

The 2,048-call workload needed 6,231,756 interpreted calls, down 176,342 (2.8%). Accounted heap grew by 7,088 bytes. The five-round wall medians moved by less than 1.4% on all four inputs. Hello and metadata improved slightly, while both call workloads slowed slightly. With a shared host and differing frontend revisions these results do not establish a speedup. The portable compiler took 1,070.2 ms on the largest input, compared with 33.9 ms for native Ziran and 24.6 ms for FTLC. The four output checks matched native Ziran byte for byte.

## Interpreter moves and equality tests

Three runs on 28–29 December used the same 16,614,024-byte compiler image (`6844da24…`) on CPU 9. `moves-before.json` used the earlier runner. `moves.json` adds `9c024ae`, which chooses the direction with fewer endangered inputs for parallel transfers and executes adjacent triples together. `equality.json` adds `d5f43ec`, which stores comparison results directly and runs successive constant equality branches in one handler. Each file contains seven rotating rounds of `paired.py --additional --guest <image> --all-hosts --rounds 7` with `ZIRAN_HOT_CODE=0`. The runner and host were stable within each run. Both hashes changed between runs. The shared host was under variable load. These are successive observations, not an isolated estimate of the effect of either change.

| Portable median in ms | Initial | Moves | Moves and equality | FTLC in final run |
| --- | ---: | ---: | ---: | ---: |
| Hello | 747.9 | 580.2 | 569.2 | 5.0 |
| Metadata | 456.4 | 432.0 | 288.4 | 5.5 |
| 512 calls | 705.9 | 527.0 | 435.1 | 9.8 |
| 2,048 calls | 1,078.5 | 1,134.0 | 1,020.6 | 32.0 |

Each workload had one output digest across all three runs and the native Ziran builds. The independent reader checked every ZX file and all toolchains ran their outputs. The final portable build took 31.9 times the FTLC median on 2,048 calls. Native Ziran took 32.7 ms. The targets still differ. Ziran emits ZX and the C tools produce Linux executables.

A separate temporary step counter found 19,378,489 successive move triples and 12,394,719 successive equality tests against constants during the 2,048-call build. The timing runs excluded that instrumentation. `tests/decoder_graph.py` in zx-runtime covers all 27 three-slot transfers in eager and resident modes. Alpha checked a separate model on 280,391 mappings of one to six slots with two possible external sources. The old rule needed 516,905 snapshots and the new one needed 291,884 across those mappings. This count is specific to the model.

## C switch dispatch

Compiler `334c1b5` sorts normalized case values once, partitions groups larger than six with unsigned comparisons and reuses the comparison temporaries. The body stays in source order. This follows the idea of choosing a dispatch strategy by case count in [FTLC switch lowering](https://github.com/rysana-os/ftlc/blob/48c7655ab593d9dcc4db158b709341d89e688f54/src/ir/switch.cpp). The implementations and target instructions differ.

`switch.json` uses `--additional` and `switch-cases.json` uses `--switches`. Both ran `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py <output> --guest <new> --reference-guest <earlier> --all-hosts --rounds 7` from this directory. The guest hashes were `e56b921c…` and `6844da24…`. Each suite pinned one native host. Hosts differed between suites, the runner stayed the same and the two guests include concurrent frontend changes. Machine load varied. Compare within rows. Each build created a new file. All outputs ran and every ZX image passed the independent reader. Native Ziran and the new guest emitted identical bytes for every program.

| Median ms | Earlier ZX | New ZX | Native Ziran | FTLC | TCC | Clang | GCC |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 651.7 | 633.6 | 27.0 | 20.7 | 2.5 | 50.9 | 27.6 |
| Metadata | 517.4 | 437.7 | 14.9 | 19.5 | 4.3 | 78.3 | 47.2 |
| 512 calls | 613.9 | 593.9 | 15.6 | 17.3 | 4.1 | 98.0 | 121.4 |
| 2,048 calls | 1384.0 | 1378.5 | 45.0 | 19.2 | 5.2 | 174.9 | 413.1 |
| 32 labels | 185.5 | 179.6 | 1.1 | 6.8 | 1.4 | 59.1 | 28.1 |
| 128 labels | 180.0 | 158.8 | 1.2 | 5.4 | 1.4 | 39.8 | 18.9 |
| 512 labels | 420.0 | 203.0 | 2.6 | 6.3 | 1.5 | 43.5 | 23.6 |

The switch fixture permutes labels using an odd stride and checks each hit and a neighboring miss. The largest switch took 51.7% less time. The 2,048-call median changed by only 0.4% and remained 71.6 times the FTLC result. `switch-heap.json` reports 6,231,756 interpreted calls in both builds, with 25,936 more accounted bytes in the new guest. Ziran emits ZX while the C toolchains emit Linux executables.

## Scaled indexing and C stack frames

On the 2,048-call build, temporary dispatcher counters found 9,914,532 constant multiplies followed by word additions, 9,934,961 adjacent constant pairs and 6,030,170 general typed memory operations. The counters ran without execution profiling, because that profile deliberately selects the ordinary interpreter. They were removed before timing. Runtime `5c20946` handles scaled offsets in one step, groups consecutive constants and handles stack entry and exit directly.

`scale-before.json` and `scale.json` use the previous seven-round `--additional --all-hosts` procedure with guest `e56b921c…` on CPU 9 and no automatic native compilation. Both the host and runner changed between runs. The portable median on 2,048 calls rose from 1,022.8 to 1,225.4 ms while FTLC rose from 13.9 to 33.4 ms. These separate runs under variable load cannot isolate the change.

`scale-paired.json` uses one temporary runner, host and guest. A temporary switch at plan construction disabled scaled arithmetic fusion and the stack handlers for the prior path. Both paths grouped constants. After one warm-up per path, ten pairs per source alternated which path ran first. Each process produced fresh output and all images passed independent reading, digest comparison and execution. The probe contains `int main(void){return 0;}` followed by a newline. All temporary controls were removed before rebuilding the production runner.

| Median ms | Prior path | Current path |
| --- | ---: | ---: |
| Probe | 188.65 | 171.61 |
| Hello | 457.80 | 511.56 |
| Metadata | 368.23 | 353.25 |
| 512 calls | 396.32 | 452.96 |
| 2,048 calls | 983.02 | 922.65 |

The paired 2,048-call median fell 6.1%. Hello and the 512-call program regressed. These mixed results do not establish a general speedup.

## Block transfers

With the fixed `e56b921c…` compiler image, `bba6878` schedules copies by dependency and `671b361` matches parameter registers to the first forward edge. All 27 three-register mappings execute both with flexible and fixed destination layouts in the runtime graph test.

| Runtime | Decoded instructions | Moves | Sum of frame slots |
| --- | ---: | ---: | ---: |
| 5c20946 | 1,663,938 | 512,346 | 93,600 |
| bba6878 | 1,663,836 | 512,244 | 93,592 |
| 671b361 | 1,658,708 | 507,116 | 93,599 |

These are static counts across 5,842 functions before execution. The 2,048-call output remained at 36,949 instructions and 2,060 moves. To count an image after building the runtime from the SDK root, run

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
cc -std=c11 -D_DEFAULT_SOURCE -DZX_PORTABLE -Izx-runtime/src -Ispec/zx-spec/src -O2 "$b/edge-counts.c" zx-runtime/src/zx/context.c zx-runtime/build/libzx.a -lm -o "$TMPDIR/edge-counts"
"$TMPDIR/edge-counts" "$image"
```

`edges.json` repeats the seven-round `scale.json` procedure on CPU 9 with automatic native compilation disabled. All four output digests match the earlier run. The portable median for 2,048 calls was 1,008.9 ms versus 34.3 ms for native Ziran and 27.0 ms for FTLC. Hello and the 512-call workload slowed down, while metadata and 2,048 calls improved. The machine load and host binaries changed between runs. The measurements do not establish a general speedup.

## Register analysis for repeated functions

`11f299a` tracks the most recent assignment to each register. A use of a copy checks whether the original has changed, replacing a scan through all registers after every write. Typed memory operations now read the three recorded operands and retain their effects even with an unused result. The runtime test exercises a fill after both source replacement and a clear, plus an out-of-bounds trap.

`c46b46c` repeats the reverse liveness walk only when new inputs reach backward branch targets. Functions with only forward branches can remove dead writes immediately during the final analysis. A temporary differential check compared each resulting opcode, operand count and operand against the exhaustive walk. All 5,841 optimized functions in the compiler and 4,100 in the 2,048-call image matched. Each image also had one function left unchanged by both paths.

`memory-shape.json` isolates just the memory operand change with the same alternating ten-pair procedure as `scale-paired.json`. Prior and current median build times in ms were 188.0 and 217.5 for the probe, 536.5 and 539.8 for Hello, 307.4 and 305.4 for metadata, 369.6 and 362.2 for 512 calls, and 868.2 and 832.0 for 2,048 calls. The largest case improved by 4.2% while the smallest regressed. The diagnostic switch was removed before building the production runner.

`facts.json` repeats the seven rotating rounds of `edges.json` after both changes. The runner digest changed during an earlier attempt, which was discarded. The accepted run kept stable binaries and the same guest and output digests. Portable Ziran took 857.2 ms on 2,048 calls versus 17.9 ms for native Ziran and 10.6 ms for FTLC. The portable wall medians all fell, but FTLC also became much faster. These separate runs cannot isolate the optimizer changes.

## Direct calls and forward branches

In the stored execution profile for the 2,048-call input, all 6,230,133 interpreted calls targeted functions with consecutive argument registers. This counts calls to eligible functions, including cold calls. It does not measure how many actually used the optimized entry. `a6cac30` gathers each input once for eligible direct calls, retains local argument copies and avoids clearing the argument registers first. `5566539` resolves forward jump chains while preserving loop entries and source events. In the fixed compiler image, 83,644 of 136,284 planned conditional steps could bypass a jump on the true path.

`direct-pairs.json` and `jump-pairs.json` each use ten alternating pairs after warm-up as in `scale-paired.json`. The direct-call experiment changed only eligibility for the new entry. The branch experiment enabled both destination shortcuts together, with ordered direct calls enabled for both paths. Both branch paths used the same step layout. Temporary controls were removed before the production build. Alpha independently calculated the median of the within-pair wall time differences and counted pairs where the new path won. Positive differences mean time saved. Separate runs experienced different loads.

| Input | Call savings, ms | Faster pairs | Branch savings, ms | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| Probe | 0.85 | 6/10 | 11.16 | 6/10 |
| Hello | 2.97 | 6/10 | 58.47 | 6/10 |
| Metadata | 4.35 | 5/10 | 46.45 | 8/10 |
| 512 calls | 20.88 | 7/10 | 14.49 | 5/10 |
| 2,048 calls | 16.18 | 7/10 | −18.98 | 5/10 |

`direct-branches.json` uses seven rotating production rounds on CPU 9 as in `facts.json`, with the same portable compiler and all four output digests unchanged. The 2,048-call median was 1,148.0 ms for portable Ziran, 57.7 ms for native Ziran and 33.6 ms for FTLC. All three slowed down versus the preceding production run. The paired results above are more informative about the individual changes.

### Provider discovery on repeated launches

`provider-pairs.json` switches between two function indexes in the same driver for ten alternating pairs. The narrower index includes native calls, services and builtins for data, HTML and pattern matching. It removed 122 function selections for the fixed compiler image. Each launch still checks the image digest and resolves current providers. `provider-verify.json` separately compares full discovery and repeated discovery using the production driver and private verification records.

| Input | Previous median, ms | Narrow median, ms | Median paired savings, ms | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| Probe | 149.70 | 154.79 | −6.49 | 2/10 |
| Hello | 374.86 | 370.94 | 4.42 | 7/10 |
| Metadata | 248.79 | 243.33 | 4.00 | 7/10 |
| 512 calls | 379.95 | 398.70 | −20.90 | 4/10 |
| 2,048 calls | 952.35 | 911.92 | −15.33 | 3/10 |

The results show no consistent elapsed-time win. On 2,048 calls the separate medians improved while seven paired comparisons slowed down. `providers.json` rotates all tools over seven rounds on CPU 9. The same guest produced the same four ZX images as `direct-branches.json`. The 2,048-call production medians were 1,093 ms for portable Ziran and 12.4 ms for FTLC. Load and executable revisions vary between runs. Ziran emits ZX and the C compilers emit Linux executables.

### Moving values at scope exit

Runtime `bf2a4f3` combines a move or pair of moves with the following scratch register clear when no branch can land between them. Planning all eligible bodies of the fixed portable compiler gave 5,839 plans. The step count fell from 1,010,603 to 995,644 with the same 307,265 copies and 62,862 clears covering 151,366 slots. These are static counts. The runner creates plans on demand.

`transfer-pairs.json` records five alternating pairs per input on CPU 9 after warming each path. A temporary planner control disabled only the combination in the prior path. The measurements used a pinned driver, checked the runner and guest digests per workload, removed previous outputs, checked each image independently and ran each result. Runs with a changed binary were discarded. The control was removed before rebuilding for production measurements.

| Input | Previous median, ms | Combined median, ms | Median paired savings, ms | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| Probe | 142.42 | 173.01 | −20.07 | 2/5 |
| Hello | 358.70 | 373.88 | −13.87 | 2/5 |
| Metadata | 235.96 | 236.23 | 0.97 | 3/5 |
| 512 calls | 394.84 | 387.73 | −27.41 | 2/5 |
| 2,048 calls | 842.54 | 806.54 | 31.48 | 5/5 |

`transfers.json` repeats the seven-round `providers.json` procedure with the same guest and identical result images. The 2,048-call production medians were 930.9 ms for portable Ziran, 47.6 ms for native Ziran and 34.2 ms for FTLC. Ziran emitted ZX and the C tools emitted Linux executables. Large variations in FTLC timing and concurrent changes to the runner and driver limit comparisons across runs. The paired results show a benefit on the largest input and mixed outcomes elsewhere.

## Precompiled functions on repeat runs

`native-startup.json` measures the guest from `transfers.json` on CPU 9. We collected interpreted entry counts on `calls-2048` with `ZIRAN_EXECUTION_PROFILE`. The 197 functions entered at least 5,000 times accounted for 5,718,914 of 6,230,134 calls. The broader profile included all 848 functions with positive counts. Each profile selected those IDs in `ziran-native-counts-v1` format with the exact guest digest. `ZIRAN_NATIVE_PROFILE` and `build --target aot` with the AOT cache disabled produced the libraries in 5.19 and 32.43 seconds respectively.

Each experiment used a private cache with the matching library linked at the runner's hot-code path. A trace confirmed loading before and after measurement. We alternated `ZIRAN_HOT_CODE=0` and `100` to compare interpretation against the prepared library without further compilation. After one warmup pair we measured three pairs per input for each profile and five more for the broad profile with runtime eeee76e. Each build started fresh, passed the independent reader, matched its paired output digest and ran with expected output. The four shared cases also matched `transfers.json` byte for byte.

With lazy decoding the 2,048-call medians were 810.1 ms interpreted and 476.1 ms with the broad profile. Setup alone costs about 98 such savings, excluding profile collection. This is a trained repeat-build experiment. Driver digests changed across experiments and the earlier broad profile measured 441.5 ms, so the data cannot isolate the effect of lazy decoding.

## In-place frames for checked arguments

`native-frames.json` compares the 848-function library from `native-startup.json` against a fresh build with the same profile and checked frame entry. Both run under the same driver and runner. After one warmup pair per input, seven pairs alternate which library runs first on CPU 9. The test switches the private cache link before each new process, verifies both library loads and checks driver and runner digests. All five outputs match the prior result images, pass the independent reader and execute correctly.

The 2,048-call median went from 416.34 to 409.66 ms. The median of the seven paired savings was 6.81 ms, with five pairs faster. The 512-call medians were 247.49 and 212.29 ms with median paired savings of 13.34 ms. Hello rose from 222.03 to 224.04 ms. Library preparation took 34.49 seconds, excluded from repeat runs.

## Page checks for small C buffers

`native-pages.json` repeats the seven-pair procedure for the in-place frame library and the new library built with the same 848-function profile. Preparation took 33.63 seconds. We verified the driver and runner before and after each case, discarding runs with changing binaries. The driver changed between cases. The runner, guest, library digests and output identities stayed fixed. Copies and frees now consult the reference-page flags even for small ranges. Markers at unaligned addresses still require a byte scan on flagged pages.

All seven pairs improved for both call-chain inputs. The 2,048-call medians went from 422.23 to 391.16 ms, with median paired savings of 35.95 ms. The 512-call medians went from 209.17 to 200.99 ms. Results were mixed on the smallest programs.

`page-filter.json` uses the same runner and guest with `--additional --all-hosts --rounds 7` on CPU 9 and `ZIRAN_HOT_CODE=0`. The driver stayed fixed. FTLC 0.5.0 took 8.35 to 9.84 ms across the seven 2,048-call builds, with median 9.04 ms. Native Ziran took 15.61 ms and interpreted Ziran took 746.96 ms. The earlier 34.17 ms FTLC median is unsuitable as a baseline for this run. The C tools produced Linux executables and Ziran produced ZX images. The independent reader accepted the images and all outputs ran correctly.

## C stack operations and direct numeric calls

`native-shadow.json` and `native-numeric.json` repeat the seven alternating pairs above with the same guest and 848-function profile. Each uses the preceding library as its control. Specializing C stack entry and exit reduced the 2,048-call median from 390.66 to 377.67 ms. Five pairs improved, with median paired savings of 10.51 ms. The 512-call median rose from 218.89 to 219.77 ms.

Routing verified numeric calls to the shared direct helper reduced static calls to `zx_op_DIRECT` from 4,425 to 1,377 in the prepared library. These are disassembly counts, not execution frequencies. The 512-call median fell from 209.44 to 199.10 ms and five pairs improved. For 2,048 calls the medians were 402.38 and 387.12 ms, but only four pairs improved and the median paired saving was 2.72 ms. The small inputs also gave mixed results. Preparation took 33.00 and 35.88 seconds respectively, excluding training.

`numeric-hosts.json` repeats `page-filter.json` separately. On 2,048 calls the interpreted guest took 754.91 ms, native Ziran 23.05 ms and FTLC 18.30 ms. FTLC took 9.04 ms in the previous experiment. Shared machine load and driver revisions vary, so use within-run comparisons. Neither prepared nor interpreted guest measurements demonstrate parity.

## Reusing the C memory descriptor

`native-descriptor.json` repeats the same experiment against the numeric-call library. The generated code still reloads the current base address after calls. The number of static call sites for `zx_ir_typed_memory` dropped from 32,839 to 10,494. Preparing the library took 40.61 seconds. All five outputs matched the previous experiment byte for byte.

On 2,048 calls the medians were 432.15 and 428.82 ms. On 512 calls they were 217.53 and 205.92 ms. Four of seven pairs improved in each test. Hello slowed from 263.57 to 293.06 ms and metadata from 168.06 to 169.47 ms. This experiment shows fewer helper calls in the machine code, with no consistent overall speedup.

## Repeated field stores

`field-stores.json` repeats the full seven-round comparison with the interpreter that combines constant offsets and C word or pointer stores. The same guest produced the same ZX output digests. On 2,048 calls, FTLC moved from 18.30 to 91.16 ms and native Ziran from 23.05 to 36.95 ms. FTLC median process CPU time also rose from 18.16 to 86.80 ms. The guest took 911.53 ms. These separate runs cannot isolate the effect of the interpreter change or establish a stable ranking between the native compilers.

## Scaled addressing after instruction rewriting

`indexed-dispatch.json` revisits the earlier scale experiment. At runtime d7f47b8 the repeated interpreter handled constant-stride multiplication and addition together only on the original instruction path. The tidy pass emitted `TIDY_SCALAR` and skipped that combination. On this compiler input the combined step never ran.

We temporarily counted transitions at the head of `zx_run_steps`, including a sentinel predecessor for each initial dispatch. Both runs used the same guest, the 2,048-call source named `big.c`, CPU 9, `ZIRAN_HOT_CODE=0` and no execution profile. Routing the rewritten arithmetic through `zx_step_scalar` reduced dispatches from 225,757,517 to 215,848,459. Alpha independently summed the transition tables. Of the 9,909,058 combined operations, 4,768,308 were followed by a word load. This last count includes any load, even when it read another address.

Runtime d41db40 also combines the load when it reads that address and the destination fits in the step. The transition counts cover the arithmetic change alone. We removed instrumentation and checked that the final runner emitted the same bytes as both counter runs and the uninstrumented control. The independent reader accepted the output and it printed 127119377. The filename differs from `calls-2048.c` in the timing suite, so compare digests only within the experiment.

`indexed-words.json` repeats the seven-round all-host comparison on CPU 9. The one-minute load average at launch rose from 22.2 in `field-stores.json` to 53.8. The 2,048-call median rose from 911.53 to 1,178.27 ms for the guest and from 36.95 to 91.89 ms for the host. FTLC fell from 91.16 to 65.37 ms. The portable compiler took 18.0 times as long as FTLC in this run. The change in dispatch count is reproducible evidence about work performed. The separate timings do not establish a speedup.

## Sparse linker relocation and self-hosting

`pool-refs.json` compares two 67-unit compiler images built with the same host. The changed inputs were `src/zx/link_strings.h` (SDK 704678f67) and `src/compiler/codegen/link.c` (compiler 6e5c880). The portable compiler runs under the ZX runner, with host-only LLVM generation excluded. The reference image passed `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B src/compiler/tools/bootstrap.py`. The native host produced the first image and two successive portable rebuilds reproduced its 16,864,728 bytes with SHA-256 `c5a93814b831e46dbe5e721c17ffa14a751ae829b107cca90b34377a73475188`. The independent reader checked each stage. The final stage compiled a separate C program, matching the host output, and the program ran successfully.

The linker now keeps references to instructions that use a string or resource. It remaps just those instructions after compaction. A separate `ZIRAN_EXECUTION_PROFILE` run on the 2,048-call input named `big.c` counted 6,234,366 interpreted calls before and 6,053,734 after. Each of `frontend_link_strings` and `zx_link_strings` went from 90,316 calls to zero on this input. Both outputs were identical and printed 127119377. The SDK test `tests/compiler/c_literal_reachability.py` also checks a mixed TypeScript and C module with 300 distinct strings spanning three relocation blocks.

Run `paired.py` with `--guest new.zx --reference-guest old.zx --additional --all-hosts --rounds 7` under the same environment and CPU affinity as the bootstrap. All four guest outputs matched across versions. The 2,048-call median fell from 1,186.10 to 1,080.30 ms, versus 58.44 ms for FTLC. The 512-call median fell from 499.78 to 486.85 ms. Hello and metadata rose from 673.78 to 693.45 ms and 416.62 to 440.11 ms respectively. Seven rounds on a shared machine leave uncertainty about the timing effects. Ziran emits portable images and the C tools emit Linux executables.

The new linker passed the same full bootstrap. All three images were 16,865,200 bytes with SHA-256 `3a88e655f64dc2018858e0b665ef537e2b06476cff29799d6faacd103867ed79`, matching the timed guest. Both builds included the same local changes to Java locale headers.

## Instruction analysis

Compiler da28e42 dispatches on the opcode before checking method names, bindings and imports. Profiling the same `big.c` reduced interpreted calls from 6,053,734 to 5,926,459. The previously unconditional `note_name`, `check_binding` and `zx01_interface` each ran 45,158 times before. Only 8,199 calls to `check_binding` remained among these helpers. The two outputs were identical, passed the reader and printed 127119377.

`opcode-analysis.json` repeats the seven-round comparison above. The two portable compiler builds used different host executables. Their recorded source inputs differed only in `codegen/link.c` and `codegen/zx01.c`. Timings used the same host and runner for both images. All four outputs matched `pool-refs.json`. On 2,048 calls the median changed from 752.81 to 738.01 ms, with a paired median saving of 7.28 ms and five faster rounds. On 512 calls just two rounds improved and the median rose from 334.28 to 339.67 ms. The host took 22.52 ms versus 25.27 ms for FTLC on the large case. The portable compiler still took 29.2 times as long as FTLC. Compare versions within a run because the one-minute load average fell from 23.3 to 12.2 between experiments.

The timed guest passed the three-stage bootstrap with 16,865,108 bytes and SHA-256 `484de1a9ab3d22163bd44306b97b7a5c319324dfe8d7fd23202af3455e6ddc60` at all stages. The separate C fixture, independent image reader and output failure tests passed.

## Deferred script globals

The C frontend resolves its own names. Compiler 1b123b0 deferred script and browser declarations until another language enters the module graph. The first Hello test exposed an implicit script created by `c99_print_program`. Compiler 6c79cfe initializes its globals before binding the synthetic print import. The SDK regression tests cover both `puts` and an explicit C import of TypeScript.

`lazy-globals.json` compares the corrected image to the guest from `opcode-analysis.json`, using the seven-round setup above. Both use the same runner and host during timing. The compiler sources also differed in `check_expression.c`, `check_types.c` and `generic_types.h` due to concurrent type-checker work. The measured differences cannot be attributed solely to the globals change. All four programs matched the prior run byte for byte and executed correctly.

| Input | Previous ZX median (ms) | New ZX median (ms) | Faster rounds | FTLC median (ms) |
| --- | ---: | ---: | ---: | ---: |
| Hello | 385.44 | 414.60 | 2/7 | 3.77 |
| Metadata | 228.99 | 231.80 | 2/7 | 4.17 |
| 512 calls | 340.80 | 326.27 | 4/7 | 4.78 |
| 2,048 calls | 723.96 | 712.73 | 5/7 | 16.03 |

In separate profiles with `ZIRAN_EXECUTION_PROFILE`, `int main(void){return 0;}` went from 20,780 interpreted calls to 13,927. The mixed C and TypeScript regression went from 1,237,436 to 1,237,438 and printed 41 then 42. The large call chain went from 5,926,459 to 5,919,612. Both versions produced identical output images for each input. The latest host median on 2,048 calls was 17.36 ms. The portable compiler took 44.5 times as long as FTLC in this run.

## Adjacent C switch labels

The FTLC binary used for the timing tables reports 0.5.0 on x64-linux. The upstream source reviewed for this change was [FTLC 0.5.4](https://github.com/rysana-os/ftlc/commit/7773ef165f5602d729ad668c44235d5949c898c5). Its [switch dispatch](https://github.com/rysana-os/ftlc/blob/7773ef165f5602d729ad668c44235d5949c898c5/src/ir/switch.cpp#L78-L122) considers target count and density and can reduce a full interval to an unsigned range test.

Ziran compiler 6f9b260 first rejects duplicate keys. It combines consecutive, ascending keys only when the labels are adjacent in the same source statement list. It compares the unsigned difference from the first key to the span, retaining the original body and fallthrough order. `grouped-switch.c` covers zero, gaps, reversed labels, fallthrough, 32-bit wraparound and 64-bit endpoints. Build it with `build/ziran-compile build "$b/grouped-switch.c" --target zx -o "$d/grouped.zx"`, check with `spec/zx-spec/build/zx01-check "$d/grouped.zx"` and run with `build/ziran-run "$d/grouped.zx"`.

| Grouped switch fixture | Before | After |
| --- | ---: | ---: |
| ZX instructions | 281 | 188 |
| ZX bytes | 2,376 | 1,700 |

Both images ran successfully. GCC and native Ziran passed the same checks, and the current host and guest emitted identical images. A separate generated test with 14 switches, 18 groups each and 270 inputs per switch returned the same checksum as GCC. Both compilers rejected a duplicate within a group. The reductions above measure emitted code size. The preceding timing table predates this change.

`grouped-keys.json` reports seven rotated rounds for the same four programs with the range change. The timed image matched all three stages of `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B src/compiler/tools/bootstrap.py` at 16,840,428 bytes, SHA-256 `84d4c94524b1306b632bfa4ad90900aad4e4a9219614f807db5e2e62b621ef22`. The independent reader, separate C compilation and execution, and failure checks all passed. The compiler included the concurrent type-checker work through 8dd9f79 and local Java locale edits. All four output images matched the previous guest and `lazy-globals.json`.

The portable compiler improved on metadata and slowed on the other three inputs. The 2,048-call median rose from 721.46 to 730.87 ms versus 19.29 ms for the native Ziran driver and 21.89 ms for FTLC. This run shows a 33.4× gap for the portable compiler. The smaller switch fixture did not translate into a consistent end-to-end improvement. The two guest builds also differ in four type-checker files, so this comparison cannot isolate the effect of range checks.

## Cache maintenance during launch

A separate launch trace showed repeated automatic cleanup reaching the 25 ms scan budget in a large development cache. Compiler 9117dea checks for active readers once for up to 16 files in one directory. Each candidate is revalidated under the lease. Enumeration still releases the lease and the scan never checkpoints pending unlinks. Explicit maintenance and the automatic scanner use the same removal path.

`retention.py` compares two builds of `tests/cache_retention.c` with `cc -std=c99 -O2`, before and after the change. It alternates order over eight pairs on CPU 9 and checks the final size each time. A complete trim of 36 old 8 KiB objects down to two took a median **215.71 ms before and 33.00 ms after**. See `retention.json`. This measures explicit maintenance. The end-to-end compiler tests use small isolated caches, so this result cannot be subtracted from their times.

## Reading initialized globals across C files

Runtime eec948d recognizes a zero-argument getter that returns the current global when it is nonzero. A missing value still runs the initializer. The interpreter keeps its call safepoint and takes the normal path on a sampling turn. No address survives between calls.

`guard-pairs.json` records alternating pairs from one experimental runner with recognition switched off and on at plan construction. Build `guard-main.c` and `guard-data.c` together and run their ZX image to check three million cross-file updates. All seven pairs improved, with medians of 138.28 and 84.81 ms. The same switch on the self-hosted compiler building the 2,048-call input saved a median 5.66 ms per pair, with five of twelve pairs slower. This small, noisy difference does not establish an overall speedup.

`guarded-globals.json` repeats `paired.py --additional --all-hosts --rounds 7` with the portable compiler from `grouped-keys.json`, automatic native compilation disabled and the experimental switch removed. All four output digests matched the earlier run. At 2,048 calls the portable compiler took 777.52 ms versus 23.52 ms for native Ziran and 18.72 ms for FTLC. The separate previous portable run took 730.87 ms. Host load and driver binaries vary between runs. The two Ziran paths emit ZX images while the other tools produce Linux executables.

## Control flow and empty data-flow passes

Compiler cea8c3f walks straight-line code directly and links pending branches through the block table. f86f3c0 classifies opcode effects by lookup. 09410d3 avoids propagating types and word ranges when no register crosses a block boundary, and skips counter analysis when no reachable addition or subtraction can benefit. The graph cleanup test checks 268,912 five-instruction graphs against an independent set-union oracle.

`flow-counts.json` records separate execution profiles of four 67-unit compiler images building the same 2,048-call source as `big.c`. Interpreted entries fell from 5,919,612 to 5,392,465, down 8.9%. All four outputs matched. The benchmark names the input `calls-2048.c` and the image embeds that name. Repeating the profile with the benchmark basename reproduced the timed digest. The compiler images also include concurrent type-checker changes and local Java locale edits. The profile records differing inputs and host digests.

`flow-inputs.json` compares the first and last guest with `paired.py --additional --all-hosts --rounds 7 --reference-guest BEFORE --guest AFTER` on CPU 9 with `ZIRAN_HOT_CODE=0`. The host and runner stayed fixed during the comparison. Every guest image matched its host output and the earlier guest. All seven rounds improved for each call chain. At 2,048 calls the median went from 701.49 to 653.73 ms, down 6.8%, with a median within-round saving of 46.1 ms. Metadata improved from 241.26 to 224.37 ms. Hello rose from 367.53 to 371.30 ms. FTLC took 10.47 ms and native Ziran 20.10 ms on 2,048 calls. Toolchain medians vary between runs on this shared machine.

## Cost of including C headers

`python3 -B header_cost.py COMPILER.zx OUTPUT.json` builds a fresh empty `main` with six header sets. Each build checks native and portable output identity, passes the independent reader and runs the result. `header-cost.json` uses the same guest as `flow-inputs.json`. The profile records function entries, not elapsed time. Header sizes include transitive dependencies and overlap between sets.

With no includes the portable compiler made 13,001 interpreted calls. Adding `string.h` raised that to 28,917 and `stdlib.h` to 195,828. With `stdio.h` the compiler read 173,033 header bytes, parsed 33,360 preprocessed tokens and made 478,822 calls. Changing the body to the Hello benchmark triggered two additional JavaScript compatibility modules in the original compiler, with 101,865 preprocessed tokens and 1,579,570 interpreted calls overall.

## Literal print programs

`literal-print.json` repeats `paired.py --additional --all-hosts --rounds 7 --reference-guest BEFORE --guest AFTER` on CPU 9 with `ZIRAN_HOT_CODE=0`. Only `core/diagnostics.c`, `core/source.h` and `semantics/binding/modules.c` changed between the compiler input manifests at `e1a5026` and `41bd592`. All four pairs of ZX image digests matched. Hello improved in six of seven rounds, from a median of 329.26 ms to 183.28 ms (44.3%). The other three medians moved by less than 1.5%. FTLC 0.5.0 varied substantially, from 17.29 to 71.41 ms on 2,048 calls. The native compilers link Linux executables while both Ziran paths emit portable images.

On `tests/benchmarks/zx01/comparison/hello.c`, `ZIRAN_COMPILER_PROFILE=1` showed 101,865 preprocessed tokens before and 33,365 after. `parents.c` and `string-number.c` disappeared from the parse list. Separate `ZIRAN_EXECUTION_PROFILE` runs of the guest compilers with hot code disabled counted 1,579,570 and 482,464 interpreted entries. `tests/compiler/literal_print.py` checks the parse list, reader and runtime output for C, Lua and Java.

## In-place graph cleanup and function records

`graph-batches.json` uses `paired.py --additional --all-hosts --rounds 11 --reference-guest BEFORE --guest AFTER` on CPU 9 with `ZIRAN_HOT_CODE=0`. It compares the compiler at `41bd592` with `31130c3`, including in-place cleanup at `02cc62f`. Only `codegen/zx01.c` differed in the compiler source manifests. Cleanup now writes live blocks over the original buffer and compacts branch arguments in order. The encoder reserves whole entry blocks, function signatures and headers, and reuses the line array. The extended-call regression in `tests/compiler/graph_cleanup.c` verifies overlapping compaction and runs the pass twice on the same storage.

On 2,048 calls the median fell from 701.74 to 687.93 ms (2.0%). The new compiler won 6 of 11 pairs on that case, 6 on 512 calls, 6 on metadata and 8 on Hello. All four image digests matched. These small changes lie within run-to-run variation. FTLC 0.5.0 took 10.39 ms on the largest case. This comparison measures full commands including launch, with portable ZX output for Ziran and Linux executables for the other compilers.

`graph-entries.json` records untimed profiles of the same `compare.call_chain` input at each of the three revisions. Run `build/ziran-compile run COMPILER.zx -- build calls-2048.c -Ispec/zx-spec/src --target zx -o fresh.zx` with `ZIRAN_HOT_CODE=0` and `ZIRAN_EXECUTION_PROFILE` pointing to a fresh TSV. Sum interpreted entries on numeric function rows and use `inspect COMPILER.zx --details` to resolve names. Counts fell from 5,392,511 to 5,314,439 and then 5,195,486, including a drop from 204,875 to 94,019 calls to `push`. The reader and runtime checked all three outputs.

## Function reachability

`prune-queue.json` compares `31130c3` with `04ac866` using the same command as `graph-batches.json` with nine rounds. `prune-share.json` records the intermediate experiment that shared unchanged instructions without stopping at full reachability. Only `codegen/zx01.c` differed in the compiler input manifests. `prune-entries.json` and `prune-queue-entries.json` use the profile method above. The intermediate version made one additional interpreted call on 2,048 calls. Stopping when every function was discovered cut `zx_function_operand` entries from 133,417 to 112,872 and total interpreted entries from 5,195,486 to 5,174,942. All four pairs of images matched in both runs.

On 2,048 calls the median fell from 722.65 to 706.38 ms, but only four of nine pairs improved and the median within-pair time ratio was 1.018. Metadata rose 4.32%. Hello and 512 calls won five of nine pairs each. FTLC 0.5.0 ranged from 14.25 to 174.46 ms on the largest input. The count reduction is reproducible, while these shared-machine timings do not establish a consistent speedup. The test in `tests/compiler/graph_cleanup.c` checks that module initializers survive, changed function IDs use private storage and unchanged code stays shared.

`prune-startup.json` runs `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B "$b/startup.py" "$d/prune-queue.zx" OUTPUT.json` with a fresh cache directory and nine rotating rounds. Median times were 97.33 ms for the usage diagnostic, 131.30 ms for an empty `main` and 207.59 ms for that same program with `stdio.h`. The first usage invocation took 1,091.12 ms and remains in the data. The usage path includes process startup, image loading, module initialization and error handling. It does not isolate the loader. Both successful cases were checked with the independent reader and run after each build.

## Image text loading

`text-load.json` isolates `zx_load_indexed_providers` on the same 16,857,952-byte compiler image as `prune-startup.json`. The harness reads the file once, times only the loader with the process CPU clock, compares every one of 6,481,494 decoded units in 10,729 texts with its wire bytes, and disposes the runtime after every load. It exercises all six orders of three executables. Each process warms up once, then records 15 loads. The median across 90 samples per version fell from 9.05 ms to 4.27 ms with the new validator and to 3.14 ms with the runtime changes (65.3% below baseline). Combined medians beat the original in all six rounds.

Build `text-load.c` at each step with the runtime library from that step. The baseline used runtime `eec948d` with spec `81c4284`. The validator measurement compiled `zx-runtime/src/zx/load.c` with spec `bd1939d` before linking to the baseline library. The final build used runtime `969e975` and the new spec. Keep only the three test executables in the temporary directory.

```sh
make -j1 -C zx-runtime SPEC=../spec/zx-spec build/libzx.a
cc -O2 -std=c11 -DZX_PORTABLE -Izx-runtime/src -Ispec/zx-spec/src -D_DEFAULT_SOURCE "$b/text-load.c" zx-runtime/src/zx/context.c zx-runtime/build/libzx.a -lm -o "$d/text-new"
taskset -c 9 python3 -B "$b/text_load.py" "$d/compiler.zx" "$d/loads.json" "$d/text-old" "$d/text-wire" "$d/text-new"
```

`text-startup.json` repeats `prune-startup.json` on its original portable compiler after rebuilding the host and runner. Medians fell from 97.33 to 71.56 ms for usage, 131.30 to 102.71 ms for an empty program and 207.59 to 172.34 ms with stdio. These separate runs include machine load and intervening checkout changes. They cannot isolate the effect of the loader alone.

`text-inputs.json` uses a fresh compiler built from 67 units and `paired.py --additional --all-hosts --rounds 9 --guest COMPILER.zx` on CPU 9 with `ZIRAN_HOT_CODE=0`. Every Ziran image matched between host and guest, passed the independent reader and ran with expected output. The metadata source now also checks unaligned text and high bits across word boundaries, so compare that row only within this run. FTLC 0.5.0 took 22.73 ms on 2,048 calls, compared with 643.47 ms for the portable compiler. Ziran produces ZX images and the four C toolchains produce Linux executables.

### SSA operands and alias resolution

`operand-flat.json` compares the previous portable compiler from `text-inputs.json` with the compiler using fixed operand prefixes, a single visit to effectful instructions and resolved aliases after folding. Run `paired.py` with `--additional --all-hosts --guest NEW --reference-guest PREVIOUS --rounds 9` on CPU 9 with `ZIRAN_HOT_CODE=0`. All four pairs emitted identical ZX files. The 2,048-call median fell from 626.47 to 610.26 ms, with seven wins in nine pairs. Hello rose from 164.12 to 166.20 ms. FTLC took 8.80 ms on the large workload, producing a Linux executable.

`operand-flat-entries.json` records separate execution profiles of the same guest pair on the large input. Interpreted entries fell from 5,153,498 to 4,941,926. The source manifests also differed in five TypeScript and semantic checking files. The comparison measures the two whole compiler images and cannot isolate the exact time saved by cleanup alone.

### Linker dependency tracing

`trace-filter.json` repeats the previous procedure with 11 pairs per case on CPU 9. `trace-filter-entries.json` compares interpreted entries with the same input and runner. Only `src/compiler/codegen/link.c` and `src/zx/ops01.h` changed between compiler source manifests. The four ZX outputs matched. Skipping instructions that cannot introduce dependencies and indexing function operands reduced interpreted entries from 4,941,926 to 4,816,707 on 2,048 calls. Elapsed time fell from 611.30 to 608.50 ms, winning eight pairs. The median within-pair ratio was 0.992. Hello rose from 168.40 to 170.56 ms and won three pairs. These small elapsed differences are within run-to-run variation. FTLC took 10.03 ms for 2,048 calls.

### Checked loads with a constant offset

`last-pairs.json` isolates runner CPU time with the portable compiler from `trace-filter.json`. Two runners linked against the same compiler archive differed in the execution loop and its register liveness pass. Eleven pairs on CPU 9 alternated launch order, passing the image and provider descriptors directly. Every output matched the earlier image digest, passed the independent reader and ran correctly. On 2,048 calls the CPU median fell from 611.15 to 592.86 ms, with nine wins. On 512 calls it rose from 261.37 to 262.61 ms, with five wins.

`last-load.json` measures the full command with runtime `608b62a` using `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py OUTPUT --additional --guest COMPILER.zx --all-hosts --rounds 11`. The large case took 614.77 ms through ZX, 14.61 ms through the host compiler and 8.94 ms through FTLC 0.5.0. The two Ziran commands emitted identical portable images. FTLC, TCC, Clang and GCC produced Linux executables. Separate full-command runs include variations in machine load and do not establish an end-to-end speedup.

### Nonlocal returns in closed C executables

`jump-flow.json` compares two 67-unit portable compiler images on CPU 9. The input manifests differed only in `frontends/c99/c99.h` and `frontends/c99/lower.c` under `src/compiler`. The candidate was built before the final formatting pass in compiler `4518d24`. Both compilers emitted identical ZX images for all four programs. Each image passed the independent reader and ran with the expected output. To repeat, use `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py OUTPUT --additional --guest NEW --reference-guest OLD --all-hosts --rounds 11`.

| Compiler image | Bytes | Decoded instructions | Moves | Total frame slots |
| --- | ---: | ---: | ---: | ---: |
| Prior | 16,885,300 | 1,691,059 | 519,854 | 95,103 |
| With call graph | 16,422,992 | 1,619,480 | 496,921 | 95,246 |

`edge-counts.c` measures the static totals before execution. The 2,048-call build improved in nine of eleven pairs. The median within-pair saving was 13.53 ms. The two elapsed medians were 606.95 and 602.83 ms. Hello went from 189.87 to 209.25 ms, with five wins. A preliminary five-round run in `jump-trial.json` had faster medians on all four inputs, so the small-program effect is uncertain. The full comparison used FTLC 0.5.0 and produced Linux executables with the four other C toolchains.

### Reusing analysis buffers

`analysis-rows.json` repeats the eleven-pair command above for compiler `bea7498` before final formatting. The portable compiler retained graph storage across functions and stopped losing a branch buffer. On 2,048 calls median peak RSS fell from 97,728 to 96,968 KiB. Elapsed time rose from 614.46 to 620.16 ms, with only three wins. `analysis-rows-entries.json` and `analysis-rows-heap.json` each show 77,949 fewer interpreted calls. Managed heap objects are separate from C buffer allocations. The two builds also differed in Java sparse array support, so these timings cannot isolate the buffer change. All four emitted programs matched byte for byte and passed validation and execution.

### Direct instruction writes

`rows-direct.json` uses the same eleven-pair protocol. The two input manifests differed only in `src/compiler/codegen/zx01.c` (compiler `b65af18`). The encoder appends instructions and source lines in available space and clears gaps in the type table. `rows-direct-entries.json` records 4,738,754 versus 4,638,227 interpreted calls to build the same 2,048-call program. All four program images matched and passed the reader and execution checks.

| Input | Before, ms | After, ms | Faster pairs | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 178.15 | 180.51 | 4/11 | −4.40 |
| Metadata | 229.19 | 229.71 | 4/11 | −7.73 |
| 512 calls | 306.90 | 293.45 | 8/11 | 18.33 |
| 2,048 calls | 651.71 | 647.17 | 7/11 | 15.60 |

Each elapsed column uses its own median. The last column uses the median of within-pair differences. The improvement was limited to the larger inputs. FTLC 0.5.0 took 21.53 ms on the largest input. This experiment measures fresh compilation into different target formats, including command startup. It does not establish parity.

### Conditional C helpers

`cond-leaf.json` repeats the eleven-pair command above for `c0196fd`. Only `frontends/c99/lower.c` differed in the compiler input manifests. Short, read-only conditional expressions are eligible for inlining and the expression budget rose from 15 to 24 nodes. `cond-leaf-entries.json` shows 4,638,227 versus 4,475,404 interpreted calls on 2,048 calls. The 67-unit compiler grew by 13,096 bytes. All four output images matched their references and passed both validation and execution.

| Input | Before, ms | After, ms | Faster pairs | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 169.40 | 168.77 | 7/11 | 0.63 |
| Metadata | 242.31 | 229.61 | 8/11 | 9.65 |
| 512 calls | 290.78 | 288.49 | 7/11 | 3.56 |
| 2,048 calls | 621.53 | 616.96 | 4/11 | −13.49 |

The separate medians fell on every input. The largest case lost seven paired comparisons, so the timings do not demonstrate a consistent speedup. FTLC 0.5.0 completed the largest case in 10.62 ms. These fresh process launches include startup, and Ziran and the other compilers target different formats.

### Consecutive checked loads and register transfers

`chain-dispatch.json` uses the portable compiler from `cond-leaf.json`. Twelve CPU profiles of the 2,048-call build on logical CPU 9 put 1,227 of 1,670 samples in `zx_run_steps`. Profile hashes identify driver, runner, guest, runner archive and source in that order. Separate builds with a counter at the step dispatcher measured 175,261,467 dispatches on runtime `608b62a` and 164,197,639 on `e248f69`. The difference consists of 4,911,325 consecutive word loads and 6,152,503 partial groups of register moves after triples. Each memory access still checks bounds and records its source location.

For timing, link each uninstrumented `execute.c` with the same SDK runner archive using `cc -std=gnu11 -O2 -Isrc -DZIRAN_POSIX_RUNNER -Imodules/host -pthread -I/usr/include/libxml2 -DZX_DIRECT_CLIB src/zx/execute.c ARCHIVE -Wl,--export-dynamic -lm -ldl -pthread -o RUNNER`. The runner receives the guest descriptor and provider configuration directly. `chain-load` is a seven-pair trial of the loads alone. `chain-moves` measures both changes over eleven pairs, rotating the four inputs and alternating the runner order. Each pair lists baseline then candidate, each as elapsed and process CPU milliseconds. Hashes identify baseline, candidate and guest. Outputs matched the prior image digests, passed the independent reader and ran with the expected results.

| Input | Before CPU ms | After CPU ms | Faster pairs | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 143.94 | 142.35 | 5/11 | −0.61 |
| Metadata | 183.79 | 182.58 | 8/11 | 0.96 |
| 512 calls | 254.10 | 253.67 | 7/11 | 2.68 |
| 2,048 calls | 582.01 | 576.50 | 7/11 | 16.01 |

`chain-launch.json` measures the full driver command separately with `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py OUTPUT --additional --guest COMPILER.zx --all-hosts --rounds 11`. Elapsed medians on 2,048 calls were 613.55 ms for portable Ziran, 19.94 ms for native Ziran and 12.41 ms for FTLC 0.5.0. The two Ziran paths generated the same ZX images. The other tools generated Linux executables. The isolated runner measurements cannot establish the size of an end-to-end improvement.

### Direct placement of shared values

Runtime `e9ba912` writes shared results into the register reserved across blocks. Aliases and incoming parameters still use explicit copies. On the fixed `cond-leaf.json` guest, `edge-counts.c` found 1,625,349 instructions before and 1,572,984 after. The entire reduction came from moves, which fell from 498,586 to 446,221. Both decodes used 95,159 register slots across 5,897 functions. These are static counts, not execution counts.

`home-pairs.json` follows the `chain-dispatch.json` protocol with `src/zx/load.c` replacing `src/zx/execute.c` in the link command. Both runners used the same archive. The candidate preceded a final refactor that reads the producer opcode only inside the branch for emitted results. The final archive independently reproduced the instruction counts. All four programs matched the earlier outputs and passed the reader and execution checks.

| Input | Before CPU ms | After CPU ms | Faster pairs | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 145.506 | 145.468 | 6/11 | 1.787 |
| Metadata | 192.989 | 186.896 | 8/11 | 7.237 |
| 512 calls | 263.290 | 254.083 | 6/11 | 12.125 |
| 2,048 calls | 593.830 | 590.002 | 6/11 | 1.725 |

`home-launch.json` repeats the separate full-command comparison from `chain-launch.json` with the final runtime. On 2,048 calls, self-hosted Ziran took 606.48 ms and native Ziran took 18.40 ms. FTLC 0.5.0 took 30.87 ms, ranging from 10.09 to 71.08 ms. The prior FTLC median was 12.41 ms. This variability accounts for most of the change in the ratio between separate experiments. The paired comparison supports only a modest improvement in the large case.

### Direct C token emission

`token-direct.json` compares two portable compilers with `paired.py --additional --all-hosts --rounds 11` on CPU 9 with `ZIRAN_HOT_CODE=0`. Both used the same pinned host during timing. All four output images matched and ran. The inputs to the two compiler builds differed in `frontends/c99/lexer.c` and `semantics/types/generic_types.h`, so timings do not isolate the lexer. The separate profile in `token-direct-entries.json` used a different host build. It recorded 4,475,394 and 4,387,193 interpreted calls on the 2,048-call case. The former included 88,213 calls to `token`. The new lexer fills the destination directly and clears token storage in batches.

| Input | Before ms | After ms | Faster pairs | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 174.46 | 177.67 | 5/11 | −3.46 |
| Metadata | 210.74 | 207.37 | 6/11 | 0.05 |
| 512 calls | 272.17 | 272.55 | 6/11 | 1.64 |
| 2,048 calls | 582.45 | 579.37 | 6/11 | 4.11 |

Elapsed times are mixed. On the largest input the portable compiler took 65.2 times as long as FTLC 0.5.0 (8.89 ms). Native Ziran took 19.11 ms. Ziran emitted ZX images and the other compilers emitted native programs.

### Borrowed C macro arguments

`macro-launch.json` repeats `paired.py --additional --all-hosts --rounds 11` and `macro-span.json` uses `--macros` in place of `--additional`. Both use `--reference-guest BEFORE --guest AFTER` with `ZIRAN_HOT_CODE=0` on CPU 9. The two 67-unit portable compiler builds differed only in `frontends/c99/preproc.c` (compiler 6b35590). All ZX digests agreed, the independent reader accepted each output and each executable produced its expected result.

Each generated row invokes a ten-argument macro, expanding the long last argument twice. Each program verifies all entries against `i + 243`. Formerly a growing argument resized every preceding argument buffer. The preprocessor now borrows the raw token ranges until expansion finishes. `macro-span-entries.json` records an untimed profile on the separate 2,048-call workload, where interpreted entries fell from 4,387,193 to 4,385,042.

| Input | Before ms | After ms | Faster pairs | Median paired saving, ms | FTLC ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Hello | 174.97 | 178.07 | 4/11 | -1.64 | 2.48 |
| Metadata | 209.70 | 210.37 | 5/11 | -1.07 | 4.35 |
| 512 calls | 292.26 | 278.59 | 10/11 | 8.86 | 6.73 |
| 2,048 calls | 613.12 | 615.68 | 2/11 | -12.55 | 13.72 |
| 128 rows | 145.55 | 149.28 | 7/11 | 2.57 | 2.78 |
| 512 rows | 252.49 | 253.49 | 5/11 | -2.25 | 3.99 |
| 2,048 rows | 722.92 | 712.30 | 7/11 | 10.62 | 6.23 |

These results are mixed. On the largest macro workload median CPU time fell from 722.70 to 712.08 ms while median peak RSS rose from 129,600 to 131,432 KiB. The large call chain was slower in nine of eleven pairs. Self-hosted Ziran still took 44.9 times as long as FTLC 0.5.0 on that input. Each timing includes startup. Ziran produces a portable image and FTLC produces a native executable.

`macro-startup.json` records nine rotations of `startup.py` on CPU 9 with the same guest and a freshly built host. The usage diagnostic took 72.97 ms at the median, including process startup, module initialization and error handling. Its first run with a fresh cache took 806.82 ms. Building an empty `main` took 98.31 ms. Including `stdio.h` increased the median to 163.44 ms. The 65.13 ms difference includes all work triggered by the header. Neither timing isolates parsing. Both successful builds passed the independent reader and ran in each round.

### Streaming Linux provider cache inputs

A temporary `clock()` probe in the driver around `driver_snapshot`, `load_for_run` and the `src` traversal inside `host_abi` measured 4.07–5.59, 9.02–11.00 and 12.34–13.23 ms of CPU time respectively over three warm Hello launches. The traversal reads all provider headers, including large generated ones, before entering the runner. Compiler 303b5d9 feeds the existing content digest in 64 KiB chunks and reuses that space through a directory tree. The old reader doubled its allocation until the complete largest header fit. The measurements below exclude the probes.

`key-stream.json` compares the FTLC-built Linux drivers before and after the change. Hold the first driver open over the second build and invoke both through `/proc/PID/fd/FD`. Use one `macro-span.zx` guest and one runner, `ZIRAN_HOT_CODE=0`, CPU 9, a private shared `XDG_CACHE_HOME` and a separate `ZIRAN_APPS_ROOT` per driver to keep verification records independent. Run `compare.command('Ziran ZX', source, dest, guest)` with each driver, deleting the destination before every build. Warm each once per input and alternate order over twelve timed pairs. All guest outputs matched the native compiler, passed the independent reader and ran with expected output. The three inputs were `int main(void){return 0;}` with a trailing newline, the standard Hello fixture and `compare.call_chain` with 2,048 functions.

| Input | Before ms | After ms | Faster pairs | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Minimal | 106.59 | 95.36 | 12/12 | 11.70 |
| Hello | 177.37 | 160.09 | 12/12 | 16.90 |
| 2,048 calls | 626.72 | 617.71 | 8/12 | 20.25 |

These are end-to-end timings with different driver binaries in a shared checkout. Savings on Hello exceed the earlier isolated header traversal time, so the full difference cannot be attributed to the reader alone. The largest case varied from a 221 ms slowdown to a 203 ms improvement within pairs. The scratch buffer bound is independent of these timings. Whole-process median peak RSS did not consistently fall.

`key-launch.json` reports a separate `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py OUTPUT --additional --all-hosts --rounds 11 --guest COMPILER.zx` run with the same portable compiler. On 2,048 calls the full portable command took 583.65 ms, native Ziran 20.38 ms, FTLC 0.5.0 9.18 ms, TCC 3.10 ms, Clang 108.28 ms and GCC 263.27 ms. The portable command took 63.6 times as long as FTLC. Both Ziran paths produced matching ZX images. The four other toolchains produced Linux executables.

### Batching field reads and tests

`field-loop.json` compares runtime e9ba912 with 01e9b2d. The latter keeps indexed addressing, word reads and common bound and sentinel tests in one interpreter loop. On 2,048 calls, counting entries to the step dispatcher in separate instrumented runs gave 163,458,815 before (`next`) and 142,997,410 after (`loop`). Two intermediate trials grouped fixed reads with comparisons (`bound`, 152,426,160) and added indexed reads (`scale`, 143,090,421). Counts measure dispatches, not elapsed time.

Both runners linked the same archive with `execute.c` built separately at `-O2`. Each pair used the same portable compiler as `key-launch.json`, preselected time and process libraries and a fresh output. CPU 9, hot code disabled, rotating inputs and alternating order. The runner starts after descriptor preparation and excludes driver discovery. Each output matched the reference image, passed the independent reader and ran with its expected status. Median process CPU time follows, with paired savings calculated before taking the median.

| Input | Before ms | After ms | Faster pairs | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 136.35 | 137.44 | 3/13 | -2.73 |
| Metadata | 176.98 | 174.90 | 10/13 | 4.16 |
| 512 calls | 239.30 | 237.41 | 10/13 | 2.37 |
| 2,048 calls | 551.60 | 533.60 | 13/13 | 18.29 |

`field-launch.json` repeats the 11-round `key-launch.json` protocol with the rebuilt SDK. Median full-command time on 2,048 calls was 570.45 ms for portable Ziran, 16.07 ms for native Ziran, 8.97 ms for FTLC 0.5.0, 3.25 ms for TCC, 115.20 ms for Clang and 269.25 ms for GCC. Portable Ziran took 63.6 times as long as FTLC. The Ziran outputs are ZX images and the other compilers emit Linux executables. The small runner regression on Hello and the unchanged rounded FTLC ratio limit the performance claim to the measured runner workloads.

### C identifier reuse and removable string tables

`word-images.json` records each compiler build and the inputs that differed from the baseline. The frontend now seeds its keyword table once and retains immutable names in the frontend arena. An earlier attempt to inline the entire lookup (`direct`) slowed three cases and was discarded. A separate bug let a shared string keep private strings from a discarded table in the image. The first correction (`final`) separated multiply referenced strings and grew the image to 16,773,800 bytes. The revised compiler (`packed`) groups private and shared byte strings separately, combining only strings with matching initializer and function users. This image was 16,600,172 bytes, still 27,272 bytes above the baseline. A TypeScript input also changed between the two fixes. `tests/compiler/c99_table_literals.py` checks interleaved private, repeated and shared strings, including a string referenced by an independent global.

`word-launch.json` uses `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py OUTPUT --additional --reference-guest BASELINE.zx --guest PACKED.zx --all-hosts --rounds 11`. Each output was rebuilt, verified and run. The compiler inputs also differed in Java and TypeScript, so the timings compare complete builds and cannot isolate the lexer. All four updated medians were slower. In a separate 2,048-call profile (`word-entries.json`), interpreted entries fell from 4,385,042 to 4,379,879. That small reduction did not produce a measured end-to-end speedup.

| Input | Earlier ZX ms | Updated ZX ms | Native Ziran ms | FTLC ms | TCC ms | Clang ms | GCC ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 163.73 | 167.63 | 3.40 | 3.10 | 1.69 | 35.46 | 15.91 |
| Metadata | 206.58 | 208.64 | 6.26 | 4.91 | 2.79 | 44.72 | 33.18 |
| 512 calls | 268.82 | 269.86 | 6.89 | 6.06 | 2.06 | 54.12 | 77.65 |
| 2,048 calls | 574.06 | 576.35 | 15.66 | 12.80 | 3.19 | 107.56 | 261.15 |

The 45.0× ratio on 2,048 calls reflects a slower FTLC 0.5.0 measurement than in the previous run. Both Ziran variants produce ZX images. The other tools build Linux executables.

### Bulk text and line-table encoding

`line-launch.json` repeats the 11-round, six-toolchain comparison above with the two guests in `line-entries.json`. Only `codegen/zx01.c` changed between their input manifests. On little-endian systems the encoder leaves encoded text bytes in place and copies the padded line table with one reservation. Other byte orders retain word conversion. The separate execution profile on 2,048 calls recorded 68,313 calls to `zx_image_word` before and 61,603 after. Total interpreted entries fell from 4,379,879 to 4,371,629. The four pairs of output digests matched and the independent reader and execution checks passed.

| Input | Before ms | After ms | Faster rounds | Median paired saving, ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 171.23 | 175.09 | 5/11 | -3.15 |
| Metadata | 306.68 | 303.65 | 7/11 | 4.39 |
| 512 calls | 281.20 | 278.71 | 6/11 | 2.94 |
| 2,048 calls | 579.00 | 576.08 | 5/11 | -0.65 |

The paired results show no consistent overall speedup. At 2,048 calls, native Ziran took 20.67 ms, FTLC 0.5.0 took 9.57 ms, TCC 3.17 ms, Clang 113.79 ms and GCC 262.50 ms. Self-hosted Ziran took 60.2 times as long as FTLC.

### Direct instruction and source-line writes

`emit-entries.json` compares portable builds that differ only in `src/compiler/codegen/emit.h`. The compiler writes instruction fields and source lines directly and calls a helper when the line buffer grows. On 2,048 calls the interpreted function count fell from 4,371,714 to 4,322,458. The output hashes matched on every workload, and every image passed independent validation and execution.

`emit-launch.json` records 11 rounds on CPU 9 with automatic native compilation disabled. Times are medians in milliseconds. The last column measures the median of the individual round differences, with positive values favoring the new build.

| Workload | Previous ZX | Updated ZX | Native Ziran | FTLC | TCC | Clang | GCC | ZX wins | Paired savings |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 172.44 | 177.01 | 3.73 | 3.71 | 1.69 | 34.27 | 16.15 | 3/11 | -3.08 |
| Metadata | 226.23 | 215.29 | 10.16 | 8.07 | 2.89 | 48.99 | 31.02 | 7/11 | 5.10 |
| 512 calls | 268.62 | 269.98 | 6.88 | 6.92 | 1.99 | 54.18 | 75.35 | 5/11 | -1.47 |
| 2,048 calls | 627.58 | 580.03 | 21.10 | 12.33 | 3.25 | 117.37 | 284.49 | 3/11 | -15.81 |

The lower median for 2,048 calls did not hold across paired rounds. The portable build took 47.0 times as long as FTLC 0.5.0 in this run. FTLC itself took longer here than in the preceding comparison, so the smaller ratio alone does not show progress.

### Register address addition and checked loads

`address-pairs.json` compares ZX runtime 01e9b2d with 841fc83 on the same portable compiler as `emit-launch.json`. Each runner linked the same SDK archive with `execute.c` built separately at `-O2`. The timing starts with provider descriptors ready. CPU 9, hot code disabled, rotating workloads, alternating order, 11 pairs. Each output matched the reference image and passed the independent reader and execution. The hashes identify the old runner, new runner and compiler image in that order. Each sample contains the old and new measurements, each recorded as wall and CPU milliseconds.

| Input | Previous CPU ms | Updated CPU ms | Faster pairs | Median paired CPU saving in ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 138.15 | 139.28 | 4/11 | -1.45 |
| Metadata | 176.71 | 175.94 | 7/11 | 2.42 |
| 512 calls | 237.31 | 237.65 | 5/11 | -1.35 |
| 2,048 calls | 538.73 | 536.14 | 9/11 | 10.49 |

Separate instrumented runs counted 142,145,763 and 139,653,721 dispatches on 2,048 calls. The combined step ran 2,526,914 times. The net reduction differs because the word-load loop can also handle adjacent comparisons. `address-load.c` produced 2058640932 with native C and both runners. `tests/zx-image/live_code/memory.c` retained its bounds error in `sum` on line 82 and identical traceback.

`address-launch.json` includes driver discovery. Repeat with `ZIRAN_HOT_CODE=0 taskset -c 9 python3 -B paired.py OUTPUT --additional --all-hosts --guest COMPILER.zx --rounds 11` from this directory. On 2,048 calls, median elapsed times were 573.03 ms for portable Ziran, 27.94 ms for native Ziran, 17.66 ms for FTLC 0.5.0, 3.06 ms for TCC, 107.10 ms for Clang and 265.18 ms for GCC. The portable compiler took 32.4 times as long as FTLC. FTLC timing varies across runs, so use paired CPU savings to assess the runtime change. Ziran emitted ZX images and the four C tools emitted Linux executables.

### Jumps and register moves

`transfer-loop.json` follows the `address-pairs.json` protocol. Runtime 9544005 enters grouped register moves directly after jumps or ordinary loop repeats and handles a jump directly after grouped moves. Trace entry, turn checks, source updates and register write order are preserved. Of 4,105,259 measured repeat transitions in the baseline, 4,061,399 went to a move, pair or triple. The comparison uses two runs of 13 pairs each with identical runner and portable compiler hashes. Each run starts with the old runner first, then alternates.

| Input | Previous CPU ms | Updated CPU ms | Faster pairs | Median paired CPU saving in ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 139.45 | 140.54 | 9/26 | -2.27 |
| Metadata | 180.07 | 178.61 | 17/26 | 2.42 |
| 512 calls | 238.15 | 238.18 | 11/26 | -0.69 |
| 2,048 calls | 537.62 | 527.70 | 20/26 | 9.15 |

For 2,048 calls, instrumented dispatch counts went from 139,653,721 (`address-after`) to 136,893,205 with only repeat-to-triple transitions (`repeat-count`) and 133,003,789 with the complete change (`repeat-final-count`). Both runners matched native C for `address-load.c`, and the bounds fault and traceback in `memory.c` were unchanged. The timing benefit was strongest for the largest input. Hello regressed and the 512-call medians were essentially unchanged.

`transfer-launch.json` repeats `address-launch.json` with the new production runner. On 2,048 calls, full-command medians were 563.70 ms for self-hosted Ziran, 17.69 ms for native Ziran, 17.51 ms for FTLC 0.5.0, 3.13 ms for TCC, 110.96 ms for Clang and 269.24 ms for GCC. Self-hosted Ziran took 32.2 times as long as FTLC in this run. These are ZX images versus native Linux executables. Use the paired measurements above for attribution.

### Straight-line graph cleanup

Compiler 071d7b4 marks live inputs in reverse for a single terminal block or a bare entry edge to a terminal block without parameters. These shapes need no dominator tree. The graph regression folds two aliases and checks that an unused division by zero still executes.

`single-launch.json` repeats the 11-round launch protocol with `--reference-guest` for the original compiler. Only `codegen/zx01.c` changed in the portable source manifests. The native driver used to produce the two compilers changed between builds. The timed pairs use one pinned host. Each output matched its control byte for byte, passed the independent reader and ran with the expected result.

| Input | Previous elapsed ms | Updated elapsed ms | Faster pairs | Median paired saving in ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 176.36 | 188.76 | 2/11 | -11.87 |
| Metadata | 215.79 | 214.71 | 8/11 | 4.58 |
| 512 calls | 271.07 | 270.18 | 6/11 | 4.24 |
| 2,048 calls | 578.92 | 571.80 | 7/11 | 18.85 |

`single-entries.json` counts 4,322,483 interpreted calls before and 4,267,179 after on 2,048 calls. `single-phases.json` records five separate profiles per compiler and input in nanoseconds after a profile-disabled check. The control ran first. Median encoding time on 2,048 calls fell from 272.40 to 250.64 ms. Hello encoding stayed near 11.3 ms and internal time fell from 100.27 to 98.01 ms. The separate profiles do not isolate the cause of the Hello launch regression. Timing gains vary across inputs and runs.

For 2,048 calls the other elapsed medians were 22.15 ms for native Ziran, 18.48 ms for FTLC 0.5.0, 3.19 ms for TCC, 115.09 ms for Clang and 272.86 ms for GCC. Portable Ziran took 30.9 times as long as FTLC. Ziran produced ZX images and the four C tools produced native Linux executables.

### Reused graph storage

Compiler d66dc0a reuses the control-flow buffer after lowering and initializes only the records the function uses. `storage-entries.json` shows 4,267,179 interpreted calls before and 4,246,674 after. Both compiler builds used the same host and differed only in `codegen/zx01.c`. Three successive bootstrap stages matched the updated guest hash. The graph test also starts with both buffers filled with nonzero bytes.

`storage-launch.json` follows the 11-pair protocol from `single-launch.json`. All four image pairs matched, passed the independent reader and executed correctly.

| Input | Previous elapsed ms | Updated elapsed ms | Faster pairs | Median paired saving in ms |
| --- | ---: | ---: | ---: | ---: |
| hello | 167.62 | 171.20 | 4/11 | -3.58 |
| metadata | 205.17 | 203.72 | 8/11 | 1.44 |
| calls-512 | 258.01 | 263.74 | 4/11 | -1.11 |
| calls-2048 | 532.95 | 535.78 | 4/11 | -1.68 |

The allocation reduction did not produce a consistent elapsed-time gain. On the largest case native Ziran took 17.80 ms, FTLC 0.5.0 took 8.71 ms, TCC took 3.05 ms, Clang took 109.44 ms and GCC took 261.23 ms. Portable Ziran took 61.5 times as long as FTLC. FTLC's median varied from 18.48 ms in the preceding run to 8.71 ms here. Use within-run pairs for comparisons. Ziran emitted ZX and the other tools emitted native executables.

### Checked little-endian word loads

Compiler be89e63 recognizes `uint32_t` assembly from four successive unsigned bytes of one pointer. The unaligned ZX load checks the complete word. The optimization excludes volatile reads and programs with memory view or page callbacks. `tests/compiler/c99_word_load.py` inspects the resulting loads and executes cases for unaligned input, volatile reads, signed bytes, two pointers and reordered bytes.

`word-load-entries.json` records 4,246,674 interpreted calls in both profiles and 61,603 entries into `zx_image_word`. Inspecting the two compilers with `inspect --details` shows this function falling from 21 to 3 decoded instructions and 100 to 36 encoded bytes. Only `frontends/c99/lower.c` changed in their input lists. The compilers were produced by different native driver builds, and the timed pairs share the same driver. The metadata fixture includes this helper. `inspect --graph` showed its four loads and arithmetic becoming a load and return, reducing the entire fixture from 1,429 to 1,411 wire instructions. Both versions passed the reader and execution tests. The other three outputs matched byte for byte.

`word-load-launch.json` follows the `single-launch.json` protocol on CPU 9. Each column of times uses its own median. Paired savings use the median of the eleven differences.

| Input | Previous elapsed ms | Updated elapsed ms | Faster pairs | Median paired saving in ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 165.83 | 163.77 | 5/11 | -0.73 |
| Metadata | 204.12 | 201.34 | 8/11 | 3.93 |
| 512 calls | 262.94 | 260.29 | 7/11 | 7.31 |
| 2,048 calls | 532.82 | 544.41 | 4/11 | -6.66 |

Full builds showed mixed results. The largest median regressed by 11.60 ms. On this case native Ziran took 17.60 ms, FTLC 0.5.0 took 9.00 ms, TCC took 3.09 ms, Clang took 107.02 ms and GCC took 256.40 ms. Self-hosted Ziran took 60.5 times as long as FTLC. The Ziran targets produced ZX images. The four C toolchains produced Linux executables.

### Planned memory operations

The 2,048-call build spent 1,090 of 1,524 sampled ticks in `zx_run_steps` over twelve runs. A separate instrumented run counted 632,011 copies totaling 29,396,014 bytes. Only 64 copies touched source pages flagged for references and none carried a live reference. Runtime 7c20bba resolves ordinary memory operations and result kinds during planning. A checked byte move handles sources without references. Overlapping copies with references still collect and restore dynamic values.

`memory-steps.json` compares 9544005 and 7c20bba with the same archive and `execute.c` compiled at `-O2`. Both used the portable compiler from `word-load-launch.json`, CPU 9 and preselected providers. Automatic native compilation was disabled. Input order rotated, runner order alternated and each fresh output matched the expected digest, passed the independent reader and executed correctly. The profile predates the timed pairs and has its own build hashes.

| Input | Previous CPU ms | Updated CPU ms | Faster pairs | Median paired saving in ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 138.28 | 138.35 | 8/17 | -0.17 |
| Metadata | 178.81 | 177.87 | 11/17 | 0.80 |
| 512 calls | 233.14 | 233.84 | 6/17 | -3.25 |
| 2,048 calls | 517.31 | 509.14 | 13/17 | 4.30 |

`memory-step-launch.json` includes the driver and provider discovery, with eleven rounds on CPU 9. On 2,048 calls, portable Ziran took 548.36 ms, native Ziran 24.26 ms, FTLC 0.5.0 11.39 ms, TCC 3.28 ms, Clang 114.56 ms and GCC 270.25 ms. Ziran emitted ZX and the other tools produced native executables. The 48.1× ratio reflects a slower FTLC run than the preceding comparison. Portable elapsed time rose from 544.41 ms. Only the paired runner test isolates the runtime change.

### Decoding shared values in two passes

On Hello, 24 runs collected 843 CPU samples. `blocks01`, `body01`, `define01`, `input01` and `emit01` accounted for 172. When register compaction changed the scratch range, the decoder previously read every block a third time to relocate shared definitions. With runtime b421eb3 shared registers follow the arguments. Scratch registers come after both. The decoder initializes scratch lifetimes as it allocates each slot and needs only one replay after discovery. `tests/decoder_graph.py` includes an argument, an entry value and a shared definition live across a scope exit.

`decode-pairs.json` compares 7c20bba and b421eb3 with the same runner archive, separately compiling `load.c` at `-O2`. It follows the `memory-steps.json` protocol with the same portable guest. The sample profile comes from a separate run before the change. All 136 fresh outputs matched the expected digests, passed the independent reader and ran correctly.

| Input | Previous CPU ms | Updated CPU ms | Faster pairs | Median paired saving in ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 144.688 | 133.051 | 15/17 | 10.330 |
| Metadata | 184.621 | 173.194 | 14/17 | 10.055 |
| 512 calls | 239.265 | 233.538 | 11/17 | 8.660 |
| 2,048 calls | 531.192 | 527.344 | 11/17 | 8.160 |

`decode-launch.json` includes driver startup and provider discovery in eleven rounds with the same guest on CPU 9. Median elapsed times on 2,048 calls were 527.02 ms for portable Ziran, 15.31 ms for native Ziran, 9.20 ms for FTLC 0.5.0, 3.15 ms for TCC, 108.29 ms for Clang and 266.07 ms for GCC. The 57.3× portable-to-FTLC ratio includes the different output formats. Ziran emits ZX while the four C tools produce Linux executables. Compare runner changes using pairs because machine load varied across runs.

### Short scalar functions

`scalar-launch.json` compares portable compilers built with the same host. The input manifests differed only in `src/compiler/codegen/zx01.c` at compiler afb5629. The new path emits a single block for short scalar functions and skips cleanup when all results are used and no constants can fold. `paired.py` ran eleven rounds on CPU 9 with `ZIRAN_HOT_CODE=0`, `--reference-guest`, `--additional` and `--all-hosts`. Each build wrote a fresh output. Both guests produced identical images on all four inputs, checked with the independent reader and by execution.

| Input | Previous median ms | Updated median ms | Faster pairs | Median paired saving in ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 174.28 | 197.32 | 4/11 | -7.16 |
| Metadata | 206.26 | 206.79 | 4/11 | -0.89 |
| 512 calls | 241.14 | 213.52 | 11/11 | 28.71 |
| 2,048 calls | 525.61 | 412.07 | 11/11 | 117.12 |

The larger call chain took 21.6% less time. Neither small input improved in the launch comparison. All runs are included. Median paired savings use differences within each round, so they can differ from the difference between medians.

`scalar-phases.json` records five separate instrumented runs per input and guest with `ZIRAN_COMPILER_PROFILE=1`. These measure work inside the compiler and exclude launch time. Median encoding time fell from 73.69 to 43.52 ms at 512 calls and from 252.98 to 130.36 ms at 2,048 calls.

On 2,048 calls the native Ziran host took 19.28 ms, FTLC 0.5.0 took 10.41 ms, TCC 3.13 ms, Clang 107.56 ms and GCC 258.96 ms. Portable Ziran took 39.6 times as long as FTLC. Both Ziran compilers emit ZX while the other compilers produce Linux executables.

### Scanning C source for line splices

`splice-pairs.json` compares two 67-unit portable compiler builds differing only in `frontends/c99/lexer.c` (compiler c25bd33). The lexer checks eight bytes at a time for question marks and backslashes before translating trigraphs and joining lines. The SDK header lexer runs inside preprocessing.

Each input from `paired.py`'s `additional_inputs` ran once per guest without profiling, then eleven times with `ZIRAN_COMPILER_PROFILE=1`, alternating which guest went first. CPU 9, a fixed host executable and `ZIRAN_HOT_CODE=0` were used throughout. All 96 fresh images matched the corresponding `decode-launch.json` digest, passed the independent reader and ran with expected output. The two arrays per case contain the previous and updated samples in round order. Times below are medians inside the compiler, excluding startup.

| Input | Lexer ms before / after | Preprocessing ms before / after | Compiler ms before / after | Faster compiler pairs |
| --- | ---: | ---: | ---: | ---: |
| Hello | 0.648 / 0.662 | 32.636 / 31.259 | 92.106 / 91.138 | 8/11 |
| Metadata | 1.290 / 1.278 | 38.295 / 36.589 | 129.472 / 127.342 | 8/11 |
| 512 calls | 6.438 / 6.121 | 33.661 / 32.378 | 155.999 / 156.130 | 7/11 |
| 2,048 calls | 23.976 / 22.514 | 37.959 / 36.197 | 349.308 / 344.805 | 9/11 |

### Direct block prefix emission

Compiler 3ebc564 writes a block prefix directly when the buffer has room. ZX specification implementation e785045 writes both counts as single bytes when each is below 128. The wire format is unchanged. The portable builds used the same host and differed only in `src/compiler/codegen/zx01.c` and `src/zx/wire.h`. Both compiled the same current inputs, including the expanded Metadata test and its updated header. Compare Metadata within this run because the source changed since earlier runs.

`prefix-launch.json` records eleven fresh builds per input and tool using `paired.py --additional --all-hosts` with both guest images, CPU 9 and `ZIRAN_HOT_CODE=0`. All outputs ran with expected results. The native Ziran compiler and both guests emitted byte-identical images checked by the independent reader. The C toolchains emit Linux executables. Times are median milliseconds including launch.

| Input | Previous guest | Updated guest | Faster pairs | Native Ziran | FTLC 0.5.0 | TCC | Clang | GCC |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 159.84 | 157.95 | 8/11 | 3.77 | 4.52 | 1.70 | 33.11 | 15.95 |
| Metadata | 189.43 | 187.90 | 7/11 | 5.06 | 3.66 | 2.67 | 37.35 | 28.91 |
| 512 calls | 224.89 | 223.15 | 7/11 | 5.62 | 3.68 | 2.01 | 48.78 | 74.82 |
| 2,048 calls | 412.33 | 409.43 | 10/11 | 15.81 | 8.82 | 3.02 | 106.33 | 263.19 |

`prefix-pairs.json` follows the separate instrumented `splice-pairs.json` protocol. Its reference digests were generated with the native host and match all four launch digests. Median encoding times fell from 10.071 to 9.918 ms on Hello, 35.721 to 35.525 ms on Metadata, 42.431 to 41.893 ms on 512 calls and 127.502 to 124.982 ms on 2,048 calls. The largest build still took 46.4 times as long as FTLC including launch.

### Smaller decoder records

Runtime `109cbfd` keeps the block and lifetime information in the SSA table. Each operand now passes an eight-byte result instead of copying the 32-byte entry. The table uses 24 bytes per value. The graph test now includes an unbox whose producer is serialized later in the image.

`result-pairs.json` isolates this change against `b421eb3`. Both runners linked `src/zx/load.c` compiled with `cc -std=gnu11 -O2` against the same open runner archive. They used the compiler image from `prefix-launch.json` and the same time and process providers. Thirteen rounds rotated the inputs and reversed runner order on alternate rounds. Each process started after provider discovery on CPU 9 with automatic native compilation disabled. Each fresh image matched its reference digest, passed the independent reader and ran with expected output.

| Input | Previous CPU ms | Updated CPU ms | Faster pairs |
| --- | ---: | ---: | ---: |
| Hello | 127.488 | 124.483 | 9/13 |
| Metadata | 167.282 | 161.604 | 13/13 |
| 512 calls | 190.791 | 189.357 | 8/13 |
| 2,048 calls | 375.513 | 376.379 | 6/13 |

Metadata improved by 3.4%. The largest input regressed by 0.2% at the median and showed no consistent benefit. The following launch measurements use a newly built 67-unit portable compiler. Both runs used `paired.py --additional --all-hosts --rounds 11` on CPU 9 with `ZIRAN_HOT_CODE=0`. Ziran emits portable ZX images and the four C toolchains emit Linux executables. Times are median wall milliseconds including startup.

| Run | Input | Ziran ZX | Ziran host | FTLC 0.5.0 | TCC | Clang | GCC |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| First | Hello | 153.60 | 4.18 | 8.74 | 1.82 | 32.38 | 15.95 |
| First | Metadata | 206.37 | 7.23 | 13.45 | 3.08 | 52.53 | 32.83 |
| First | 512 calls | 226.87 | 7.23 | 11.30 | 2.04 | 52.26 | 85.43 |
| First | 2,048 calls | 398.24 | 13.67 | 31.86 | 3.17 | 102.66 | 259.54 |
| Repeat | Hello | 238.34 | 4.12 | 5.88 | 2.02 | 37.47 | 16.44 |
| Repeat | Metadata | 229.25 | 9.81 | 14.27 | 2.93 | 45.65 | 32.96 |
| Repeat | 512 calls | 236.05 | 7.10 | 9.69 | 2.20 | 53.15 | 78.71 |
| Repeat | 2,048 calls | 448.26 | 27.39 | 22.30 | 3.40 | 118.68 | 288.51 |

FTLC varied from 12 to 116 ms on the largest case in `result-launch-first.json`, prompting the repeat in `result-launch.json`. The guest stayed fixed, but the host and runner hashes changed between runs in the shared checkout. The largest guest build took 12.5 and 20.1 times the respective FTLC medians. The earlier FTLC median was 8.82 ms. These changes in the comparison baseline make the ratios unreliable measures of progress. Use the fixed-image pairs above to assess the decoder change.

### Checking ZX operands in one pass

Runtime `bbfb4d9` collects scalar call counts and the highest resource index during operand resolution. It checks the index after reading the resource table and still validates every cold body on first use. The portable compiler uses this reader to verify the bytes it produces. The two 67-unit compiler input manifests differed only in `src/zx/read01.h`.

`checks-launch.json` records `paired.py --additional --all-hosts --rounds 11` with both guest images on CPU 9 and `ZIRAN_HOT_CODE=0`. Both used the same host and runner. Median launch times include startup. All times below are milliseconds. Faster pairs count full builds where the updated guest won. The last column shows median encoding times from the separate instrumented `checks-pairs.json` run, following the `prefix-pairs.json` protocol. All four inputs produced identical native Ziran and portable Ziran images, verified by the independent reader and execution. The other compilers produced Linux executables.

| Input | Prior ZX | Updated ZX | Ziran host | FTLC 0.5.0 | TCC | Clang | GCC | Faster pairs | Encode before / after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 251.83 | 244.74 | 7.30 | 18.62 | 2.71 | 79.81 | 25.66 | 6/11 | 10.087 / 9.715 |
| Metadata | 268.81 | 258.94 | 16.50 | 13.80 | 3.40 | 74.25 | 41.82 | 8/11 | 37.560 / 39.942 |
| 512 calls | 310.77 | 275.17 | 10.22 | 20.18 | 2.88 | 81.37 | 92.11 | 7/11 | 44.914 / 43.188 |
| 2,048 calls | 506.31 | 489.94 | 61.97 | 42.65 | 3.84 | 146.57 | 356.08 | 6/11 | 137.291 / 136.990 |

The largest build improved in six of eleven launch pairs. Encoding improved in eight of eleven pairs on that input, but regressed on Metadata. FTLC took 42.65 ms on 2,048 calls in this run, compared with 8.82 ms in `prefix-launch.json`. The 11.5× gap here reflects substantial timing variation across runs. It does not establish a sustained narrowing of the gap.

`checks-entries.json` records a separate `ZIRAN_EXECUTION_PROFILE` run on CPU 7 using the same guest, source and output hashes as the 2,048-call launch comparison. Interpreted calls fell from 3,643,527 to 3,606,580. The entire difference comes from avoiding 36,947 calls to `check_operand01` for instructions without arithmetic function operands. Both versions decoded 32,891 instructions and resolved 4,100 calls. These are function entry counts, independent of the timing results.

### Advancing through expanded C tokens

Compiler `2f164d1` advances a pointer through the expanded token list. The preprocessor appends one end marker outside the token count. Only c99.h, parser.c and preproc.c changed between the two 67-unit manifests. Both images passed the independent reader. The updated compiler is 5,472 bytes smaller.

`cursor-launch.json` uses `paired.py --additional --all-hosts --rounds 11` on CPU 9 with `ZIRAN_HOT_CODE=0`. Median wall times include launch and output. CPU times cover the two portable compilers. Wins count faster wall times in paired rounds. `cursor-pairs.json` records a separate alternating run with compiler profiling, one warmup and 11 measured pairs per case on the same host and CPU. Parse times are median self times. All times below are milliseconds. Native and portable Ziran produced byte-identical images checked by the independent reader and execution. The other compilers produced native executables.

| Input | Prior ZX | Updated ZX | Ziran host | FTLC 0.5.0 | TCC | Clang | GCC | Wins | CPU before / after | Parse before / after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 265.75 | 245.38 | 5.48 | 12.42 | 2.21 | 60.04 | 24.91 | 6/11 | 265.32 / 243.05 | 54.270 / 50.457 |
| Metadata | 396.34 | 393.23 | 22.12 | 18.44 | 5.05 | 89.09 | 62.48 | 4/11 | 390.02 / 391.23 | 46.491 / 55.919 |
| 512 calls | 406.16 | 414.97 | 12.56 | 66.79 | 3.23 | 104.61 | 134.09 | 5/11 | 403.92 / 411.88 | 77.376 / 64.685 |
| 2,048 calls | 597.80 | 588.46 | 42.35 | 66.79 | 4.68 | 181.79 | 472.95 | 7/11 | 596.58 / 585.25 | 101.983 / 97.006 |

The largest case took 8.8 times as long as FTLC. Parsing improved in 8 of 11 pairs on this case. The 512-call launch median regressed despite faster parsing in the separate profile. Metadata parsing also regressed. The load average started at 18.73, and FTLC itself varied from 8.82 ms in the earlier prefix run to 66.79 ms here on 2,048 calls. These samples show mixed results and cannot establish a sustained overall speedup.

### Decimal scanning and C call operands

Compiler `d74cd97` reads decimal integers of up to nine digits with an optional unsigned suffix in one pass. It shares storage for their spellings and reads single punctuation marks from the shared table. Compiler `fac90d0` reuses the current output function and sizes each call's operands once, keeping up to eight words on the stack. The first pair of 67-unit manifests differs only in `lexer.c` and `core/punctuation.h`. The second differs only in `frontends/c99/lower.c`. Both pairs include the same local Java edits.

Each `*-launch.json` uses `paired.py --additional --all-hosts --rounds 11` with `--guest` and `--reference-guest` on Omega CPU 9 with `ZIRAN_HOT_CODE=0`. Medians in milliseconds include process startup and fresh output. Wins count lower wall times in paired rounds. The standalone reader checked every ZX image. Both portable compilers and the Ziran host emitted identical bytes for each case. The other tools produced Linux executables. All outputs ran with expected results.

Each `*-pairs.json` records a separate run on the same CPU. One execution profile per image counts interpreted function entries. Eleven further compiler profiles alternate the first guest by round. Each output matched its launch digest and passed the reader and execution. Phase times are median self milliseconds, excluding startup. Lexing covers the source file. Header lexing is part of preprocessing. Each comparison has its own baseline because host load varied.

#### C decimal literals and punctuation (`decimal-scan`)

| Case | Prior ZX | New ZX | Host | FTLC | TCC | Clang | GCC | Wins | CPU before / after | c99.lex before / after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 206.23 | 186.01 | 5.56 | 10.64 | 2.31 | 46.58 | 19.49 | 6/11 | 203.27 / 185.76 | 0.655 / 0.641 |
| Metadata | 227.30 | 213.53 | 7.94 | 9.63 | 3.37 | 49.33 | 35.28 | 9/11 | 217.38 / 213.34 | 1.326 / 1.336 |
| 512 calls | 307.16 | 314.28 | 9.04 | 17.02 | 2.58 | 86.16 | 130.94 | 6/11 | 307.00 / 313.99 | 6.451 / 5.956 |
| 2,048 calls | 513.89 | 499.79 | 30.40 | 61.29 | 4.42 | 187.13 | 454.82 | 7/11 | 513.63 / 476.11 | 24.394 / 21.489 |

On 2,048 calls the portable compiler made 160,391 fewer interpreted calls. It took 8.2× the FTLC median. Slower launch medians on 512 calls.

#### C call operands (`call-storage`)

| Case | Prior ZX | New ZX | Host | FTLC | TCC | Clang | GCC | Wins | CPU before / after | c99.lower before / after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 192.25 | 195.06 | 4.33 | 8.68 | 2.07 | 46.20 | 20.61 | 7/11 | 192.07 / 194.88 | unreported |
| Metadata | 251.31 | 248.70 | 11.84 | 11.34 | 3.60 | 55.71 | 38.68 | 5/11 | 250.96 / 248.46 | 10.728 / 11.758 |
| 512 calls | 310.02 | 307.81 | 13.28 | 24.39 | 2.54 | 88.90 | 131.53 | 5/11 | 309.62 / 305.25 | 19.300 / 20.748 |
| 2,048 calls | 637.41 | 633.70 | 50.43 | 44.63 | 5.13 | 221.80 | 442.65 | 5/11 | 623.26 / 629.01 | 56.645 / 56.947 |

On 2,048 calls the portable compiler made 65,710 fewer interpreted calls. It took 14.2× the FTLC median. Slower launch medians on Hello.

Across both changes the 2,048-call build went from 3,556,478 interpreted entries to 3,330,377 (6.4% fewer). The lexer cut `str_digit` calls from 50,200 to 1,567. The operand change removed 51,351 lookups of the current function in the C emitter. On that input the second change took more CPU time and won only five launch pairs. All three reported C lowering medians rose. There is no consistent end-to-end win for the operand change in this run.

### Inlining checked word reads (`757369e`)

The two portable compiler builds differ only in `frontends/c99/lower.c` among the tracked bootstrap inputs. Both include the same local edits. `word-inline-launch.json` uses the preceding 11-round launch setup on CPU 9, with hot code disabled. `word-inline-entries.json` records separate execution profiles in prior, updated and native order. The two runs used identical host and runner binaries. The independent reader accepted the ZX images and all programs ran with expected output.

| Case | Prior ZX | New ZX | Host | FTLC | TCC | Clang | GCC | Wins | CPU before / after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 254.77 | 216.52 | 4.82 | 10.47 | 1.96 | 47.07 | 21.82 | 7/11 | 254.32 / 216.19 |
| Metadata | 265.09 | 260.08 | 12.34 | 10.91 | 4.33 | 57.22 | 42.03 | 7/11 | 253.34 / 259.74 |
| 512 calls | 321.96 | 326.70 | 9.91 | 15.30 | 2.66 | 92.47 | 117.57 | 5/11 | 319.82 / 315.22 |
| 2,048 calls | 541.51 | 596.34 | 32.77 | 37.72 | 3.62 | 148.33 | 395.88 | 4/11 | 540.81 / 594.60 |

The new compiler replaced 61,597 calls to `zx_image_word` on 2,048 calls. Total interpreted entries fell from 3,330,377 to 3,268,780. Metadata fell from 11,752 to 11,696 bytes, with 618 helper calls removed. The new guest matched native output byte for byte on every case. Only Metadata differed from the prior guest.

The 2,048-call median rose 10.1% and CPU time also rose. Portable Ziran took 15.8× as long as FTLC on that input. Hello and Metadata improved in 7 of 11 pairs each, while both call tests had higher medians. The shared machine's one-minute load average started at 18.13. Fewer calls did not translate into a consistent speedup.

The 24-round repeat (`word-inline-repeat.json`) alternated which guest launched first and checked the runner between rounds. The previous rotation put the new guest first in most rounds. Both builds used the same two portable images as before, with a freshly built host and runner. The one-minute load average started at 51.94. On 2,048 calls the new guest won 9 of 24 pairs. Wall medians were 847.32 and 873.56 ms, CPU medians 838.12 and 856.13 ms. The median within-pair increase was 36.43 ms. Native Ziran took 96.42 ms and FTLC took 132.61 ms. The independent reader and execution checks passed throughout. Rebuilds that changed the runner invalidated earlier attempts and are excluded.

`word-inline-phases.json` records one execution profile and 16 alternating profile pairs on 2,048 calls, separate from the launch tests. The guest images differed only in C lowering among tracked bootstrap inputs. Encoding self time fell from 154.21 to 146.71 ms and won 10 pairs. Median time inside the compiler was nearly flat at 406.45 and 407.87 ms. The measured encoding improvement and smaller Metadata image do not establish a faster overall launch.

### Nested C pointer reads (`151bccb`)

`chain-inline-launch.json` used `paired.py --additional --all-hosts --rounds 10` with both guests on Omega CPU 9, hot code disabled and alternating guest order. The host binary stayed open by descriptor while another build replaced its path. The runner hash stayed the same. All ZX outputs from both guests matched native Ziran and passed the independent reader. Every output ran correctly. The starting and ending one-minute load averages were 48.19 and 34.25. These builds also differed in four TypeScript and type-checking files listed in `chain-inline-entries.json`, so time differences cannot be attributed solely to the C change.

| Case | Prior ZX | New ZX | Host | FTLC | TCC | Clang | GCC | Wins | CPU before / after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Hello | 258.82 | 305.40 | 10.48 | 16.53 | 3.11 | 79.39 | 40.22 | 3/10 | 257.94 / 303.46 |
| Metadata | 399.11 | 362.29 | 20.93 | 34.99 | 4.59 | 104.01 | 73.34 | 5/10 | 398.07 / 356.65 |
| 512 calls | 405.42 | 435.06 | 15.97 | 26.64 | 3.75 | 120.18 | 170.62 | 4/10 | 401.36 / 431.27 |
| 2,048 calls | 636.93 | 768.69 | 36.65 | 43.78 | 5.28 | 226.78 | 407.23 | 2/10 | 627.52 / 763.40 |

On 2,048 calls, `function_pointer` went from 45,153 interpreted calls to zero. Total entries fell from 3,268,781 to 3,215,395. Hello rose by 28 entries. Metadata was the only launch median to improve. On the largest case the new guest took 17.6× as long as FTLC and won two pairs. `chain-inline-phases.json` records a separate execution profile and 16 alternating profile pairs. Median C lowering time rose from 70.90 to 78.78 ms and won 7 of 16 pairs. Overall compiler time excluding launch rose from 472.73 to 480.84 ms. The median within-pair change was −4.00 ms. These results show no reliable compiler speedup.

### Restricting inlining to nested field comparisons (`eca2718`)

`member_reads.py PRIOR BROAD SELECTED member-reads.json` builds four million-iteration programs with three portable compilers and native Ziran. Each program checks its sum. Every image passed the independent reader and execution. The selected compiler produced the exact prior bytes on plain reads and guards, and the exact broadly inlined bytes on both comparisons. Native Ziran agreed in all four cases. The benchmark ran the two distinct images for each workload in 12 alternating pairs with hot code disabled on CPU 9. Times measure program execution including launch, separate from compiler speed.

| One million iterations | Prior (ms) | Broad inlining (ms) | Selected output (ms) |
| --- | ---: | ---: | ---: |
| Plain read | 41.21 | 49.12 | 41.21 |
| Null guards followed by a read | 44.14 | 62.32 | 44.14 |
| Field compared with a constant | 35.37 | 20.89 | 20.89 |
| Type check with a nested comparison | 45.12 | 36.64 | 36.64 |

The selected rule avoids the two slowdowns while retaining the faster comparisons. A separate run in which the runner changed was rejected.

`member-compare-launch.json` compares the selected rule with the compiler before nested inlining on 2,048 calls. It uses `paired.py --additional --case calls-2048 --all-hosts --rounds 12` on CPU 9, hot code disabled. The portable builds differed in 35 tracked bootstrap inputs including other frontend and HTML changes. Both portable compilers matched the native ZX bytes. All outputs passed execution and the ZX images passed independent validation. The shared machine’s load average started at 36.36.

| Prior ZX | Selected ZX | Native Ziran | FTLC | TCC | Clang | GCC |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 621.89 | 613.72 | 48.92 | 106.72 | 5.84 | 211.07 | 499.03 |

These are median build milliseconds including startup. The selected compiler took 5.75× as long as FTLC. It won 5 of 12 pairs. CPU medians were 607.98 and 613.11 ms, and the median within-pair wall time increased by 49.24 ms. The lower wall median alone does not establish a sustained improvement.

### C stream headers, callback entries and ZX reader operands

These 29 December runs on Omega used CPU 9, the 67-source portable compiler and `ZIRAN_HOT_CODE=0`. `paired.py --additional --case calls-2048` measures launch through exit for each fresh build. It checks the output against native Ziran, runs the independent reader and executes the result. Every 2,048-call result here has the same SHA-256 beginning `5241c3cf7f2e`. The files identify each executable and image by digest. The checkout was shared, and the host and runner changed between trials. Compare columns within each trial.

| Alternating trial | Pairs | Reference median ms | Trial median ms | Trial wins | Median paired saving ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| `short-operands.json`, spec b07a9af | 11 | 335.48 | 337.89 | 7 | 4.32 |
| `c-entry.json`, compiler 60eb1a1 | 11 | 327.14 | 315.16 | 7 | 11.00 |
| `reader-slots.json`, runtime 7c8b17c | 13 | 317.56 | 318.27 | 8 | 1.84 |

The first and last trials have mixed wall-time results. In `reader-slots-phases.json`, 15 additional alternating pairs used `ZIRAN_COMPILER_PROFILE=1` on the same input. All outputs matched the checked image. The encoding phase includes reading the image back. Its median fell from 90.29 to 89.23 ms, winning 12 of 15 pairs with a median paired saving of 1.79 ms. The phase totals exclude startup.

Compiler 8b30e25 shares the floating-point operations used by narrow and wide formatting without parsing the entire math library for stdio. `stdio-before.json` and `stdio-suite.json` use nine rounds of `paired.py --additional`, the latter with `--all-hosts`. The compiler images, runners and hosts differ across these two runs, so the differences include other changes.

| Workload | Earlier portable ms | Later portable ms | Later native Ziran ms | Later FTLC ms |
| --- | ---: | ---: | ---: | ---: |
| Hello | 137.37 | 129.90 | 2.85 | 3.06 |
| Metadata | 169.23 | 149.20 | 4.47 | 6.76 |
| 512 calls | 182.75 | 171.15 | 4.92 | 3.90 |
| 2,048 calls | 345.57 | 305.01 | 11.18 | 9.13 |

### C parser operands

Compiler 276606d sends ordinary identifiers and literals to the postfix parser and avoids repeated promotions for identical integer types from `int` through `unsigned long long`. The parser keeps its existing checks for `_Alignof`, `offsetof`, narrow types, pointers and mixed arithmetic.

`integer-operands.json` records 13 alternating pairs on CPU 9 with `paired.py --additional --case calls-2048 --rounds 13` and hot code disabled. The reference was the guest from `reader-slots.json`. Launch-to-exit medians were 302.84 ms before and 293.23 ms after, with CPU medians of 302.66 and 293.06 ms. The candidate won 9 pairs, saving 9.01 ms at the median within pairs. All outputs matched the native compiler, passed the independent reader and ran correctly.

`integer-operands-phases.json` records 13 separate alternating profiles. The parser took 40.62 and 36.54 ms at the median, improving in 12 pairs. Profile totals exclude startup. The 2,048-call launch median remained 93.23 ms above 200 ms.

### Short scalar blocks

Compiler 75e73d9 checks a bitmap before looking for matching expressions. A possible match still needs identical operands. The encoder initializes the general lowering state only for functions that need it and records source positions through the last potentially trapping instruction or call.

`scalar-search.json` records 13 alternating launch-to-exit pairs on CPU 9 with `paired.py --additional --case calls-2048 --rounds 13` and hot code disabled. Median time was 396.39 ms for the guest from `integer-operands.json` and 377.34 ms for the new guest, which won nine pairs. The checkout also changed between guest builds, and the one-minute load average was 29.7. A separate instrumented trial found a median paired gain of only 0.54 ms in body encoding across 13 pairs. The full launch difference cannot be attributed to the encoder alone.

### C directive scan

Compiler ed97223 sends ordinary tokens to the parser while scanning for directives, up to a possible macro, pragma, annotation or invalid preprocessing number. A pending invocation still spans an include return.

`directive-scan-phases.json` contains 13 alternating profiles for 2,048 calls on CPU 9, with hot code disabled and profiling enabled. The `scalar` guest is the trial from `scalar-search.json`. The `prefix` guest reduced median preprocessing time from 31.19 to 27.59 ms and won ten pairs. The median paired reduction was 4.19 ms. Both guests wrote the same bytes as the native reference in every profile. Phase times exclude launch. A separate launch trial was rejected because the SDK headers changed during measurement.

### Static tables and numeric entries

Both files record nine alternating pairs from `paired.py --additional --case calls-2048 --rounds 9` on CPU 9 with `ZIRAN_HOT_CODE=0`. Times cover launch through exit. The independent reader checked each output and the executable had to print the expected result. The one-minute load was above 50 throughout the recorded endpoints. Other frontend changes also landed between builds. Compare the paired samples within each file, without attributing the timing differences to one edit.

- `dense-tables.json` compares the earlier compiler with a build including c2f810c. Decoded `__c_init` instructions fell from 130,946 to 85,694 across the full compiler. The new build took 583.10 ms at the median versus 564.58 ms previously and won four of nine pairs. Both produced identical images.
- `numeric-entries.json` compares the next pair with and without d4b52b9. Sharing a numeric entry for short single-argument integer functions reduced the output from 4,101 to 2,053 functions and from 338,744 to 287,544 bytes. The new build took 648.45 ms at the median versus 692.50 ms and won six of nine pairs. Median CPU times were 639.08 and 644.07 ms respectively.

### Scalar temporary registers

Compiler dd9f91b reuses scalar temporaries between statements, bounding each run with periodic scope exits. The 2,048-call image shrank from 287,544 to 259,788 bytes and from 34,895 to 30,926 decoded instructions. Both builds printed `127119377` and passed the independent reader.

Both trials used 11 alternating pairs on CPU 9 with `paired.py --additional --case calls-2048 --rounds 11` and hot code disabled. The reference guest is the numeric-entry build. One-minute load averages at the endpoints ranged from 74 to 79, and the checkout changed between builds. These samples give mixed evidence on elapsed time.

- `scalar-scratch-initial.json` recorded 671.62 ms versus 671.14 ms for the reference, winning five pairs. Median CPU time fell from 638.28 to 607.56 ms.
- `scalar-scratch.json` includes the correction for intervening empty statements. The median was 781.57 ms versus 864.84 ms, winning seven pairs. Median CPU time fell from 722.15 to 667.56 ms.

### Forwarding exact integer results

`numeric-forwarding.json` compares the guest from `scalar-scratch.json` with a build including compiler c60c7ea and the shared SSA cleanup in 3b9edfe. Both builds retained all 2,053 functions. Passing an exact result directly to the next compatible call reduced decoded instructions from 30,926 to 26,892 and image size from 259,788 to 235,972 bytes. Each image passed the independent reader and printed `127119377`.

The 11 alternating pairs used CPU 9, hot code disabled and `paired.py --additional --case calls-2048 --rounds 11`. Median elapsed time was 718.22 ms versus 792.48 ms and the new guest won eight pairs. The median paired gain was 18.56 ms. CPU medians were 635.98 ms versus 667.78 ms. Load averages at the endpoints were 76.2 and 74.1. The results include other checkout changes between builds.

### Cross-file initialization checks

`c-startup-calls.json` compares the 67-source portable compilers before and after recognizing callback exports in compiler 4b9a7f0. Both produced the same 235,972-byte image, passed the independent reader and printed `127119377`. Separate runs with `ZIRAN_EXECUTION_PROFILE` recorded 204,984 versus 53,064 calls to `__c_static` and 2,310,039 versus 2,160,109 interpreted function entries. The guest images include other checkout changes.

The same 11-pair command on CPU 9 with hot code disabled showed no clear elapsed-time improvement. The median fell from 735.68 to 734.20 ms, but the new image won only four pairs and the median paired difference was 29.93 ms slower. CPU medians were 613.49 and 609.55 ms. The one-minute load average ranged from 135.3 at the start to 130.9 at the end. Both first-round outliers are included.

### C scopes and arithmetic

Each comparison built two portable compilers from the same 67 sources with one host. An in-memory source overlay selected the earlier version of the affected files for the reference. The launch runs used CPU 9, `ZIRAN_HOT_CODE=0` and `paired.py --additional --case calls-2048`. All outputs matched the native compiler byte for byte, passed the independent reader and printed `127119377`. The separate `-phases.json` files record 13 alternating pairs with compiler profiling enabled. Times below are medians in milliseconds.

| Change | Launch pairs won | Reference → trial | CPU | Profiled phase | One-minute load at start and end |
| --- | ---: | ---: | ---: | --- | --- |
| `c-scopes.json`, parser and header in 6c7621b | 7/21 | 612.45 → 646.89 | 584.85 → 584.01 | Parse 113.15 → 111.96 | 74.8 → 80.9 |
| `c-arithmetic.json`, lowering in ff38ad2 | 7/15 | 964.49 → 828.37 | 709.70 → 692.21 | Lower 69.11 → 75.77 | 107.3 → 120.1 |

Neither trial showed a consistent launch improvement. The median paired elapsed times increased by 13.57 and 70.11 ms respectively. The arithmetic change reduced interpreted entries from 2,080,683 to 2,015,043 in separate execution profiles. In particular, calls to `linear_special` fell from 20,532 to 4,105.

### C closure initialization and startup

Compiler 026e5d9 reuses one register to publish successive closures. All three bootstrap stages produced the same 16,854,852-byte image (`74e576fb0713549fb31474c9cedda0e3656547dc9000fff57fb3ab9ac963d86e`). The independent reader and bootstrap smoke test passed. The following runs used logical CPU 9 and disabled hot code.

- `c-closures.json` alternates 13 pairs of 67-source guests differing only in C lowering. Both compiled the 2,048-call input to identical bytes and the result printed `127119377`. Interpreted entries fell from 2,014,593 to 2,012,546. Median launch time rose from 733.84 to 747.60 ms and CPU time from 613.25 to 635.97 ms. The new guest won five pairs. This change bounds register use without demonstrating a speedup. The output differs from earlier runs by one byte due to an SDK header change, confirmed by compiling with both header versions.
- `c-closures-suite.json` records nine rounds of `paired.py --additional` with the new guest. Portable Ziran took 481.51 ms at the median on 2,048 calls. The independent reader and execution checks passed. Load averages varied substantially between runs.
- `c-closures-startup.json` records nine rotations of `startup.py` including a cold first launch. Median usage, empty C and stdio times were 233.64, 282.31 and 265.86 ms. `c-closures-headers.json` separately counts interpreted calls with `header_cost.py`. Including stdio raised entries from 11,237 to 250,390.
- `argument-reads.json` measures the runner alone with the same guest and fixed providers. The trial read ordered direct-call arguments with `zx_transfer_register` in place of a full value assignment. Over 21 alternating pairs, median elapsed time increased from 386.74 to 410.13 ms and CPU time from 382.35 to 409.24 ms. The trial won seven pairs and was discarded. These timings exclude driver startup.

### Forward references and verification

Runtime 2d904ba queues only function bodies that can contain forward references and uses each function's checked wire signature. The three bootstrap stages each produced 16,877,724 bytes with SHA-256 `f3ed1f4ce12a2b12787f52fd0a51149f738aafe0b8888d458addb20dadbb6c14`. The independent reader and bootstrap smoke tests passed. The old and new readers agreed on acceptance and diagnostics for 12,012 comparisons across four modes.

`reader-references-launch.json` records 15 alternating pairs from `paired.py --additional --case calls-2048 --rounds 15` on CPU 9 with hot code disabled. The guests differed only in `read01.h`. Both produced the same 235,972 bytes and printed `127119377` when run. The median fell from 457.83 to 413.06 ms elapsed and from 445.02 to 412.42 ms CPU. The new guest won nine elapsed pairs. Separate profiles in `reader-references-phases.json` show the opposite trend for encoding, which rose from 96.66 to 108.97 ms and improved in only three of 13 pairs.

`reader-references-verify.json` isolates the work with two instrumented guests. Each loaded and disposed of the same emitted image six times per build. `references` times the resolution loop and `verify` measures the rest of the six loads and disposals. `verification_ms` divides their sum by six. Resolution improved in all nine pairs with a median paired saving of 0.66 ms per load. Whole verification improved in only three pairs. The loop savings explain little of the observed launch difference. These profiles are separate from launch timings.

### Discarded allocation, parser and interpreter trials

These trials used CPU 9, hot code disabled and the same 2,048-call input. All comparisons checked the emitted bytes. Times are medians in milliseconds. The `-phases` files record separate instrumented runs.

| Files | Trial | Elapsed wins | Elapsed | CPU | Phase |
|---|---|---:|---:|---:|---:|
| `c-reserve-launch.json`, `c-reserve-phases.json` | Reserve 512 bytes for packed instructions in numeric entries | 6/13 | 407.47 → 424.21 | 402.86 → 423.18 | Lower 32.53 → 32.88 |
| `c-builtin-launch.json`, `c-builtin-phases.json` | Check the name prefix before testing for builtins | 7/15 | 378.58 → 388.23 | 375.78 → 384.01 | Parse 54.13 → 51.14 |
| `store-fields-pairs.json` | Fold a dead temporary address into a checked field store | 7/21 | 345.80 → 344.27 | 345.18 → 335.17 | Runner only |

The first two trials include driver startup. The field store trial held the guest and provider binaries fixed and omitted driver startup. Its median paired elapsed time increased by 17.99 ms. Runtime test 851164c retains coverage for unaligned field stores and bounds errors.

### Checking simple integer declarations and leaf functions

Three trials used the 67-source portable compiler with `ZIRAN_HOT_CODE=0` on logical CPU 9. The `-launch.json` files contain 15 alternating pairs from `paired.py --additional --case calls-2048 --rounds 15`. The independent reader and execution checks passed. Every guest produced the same 235,972-byte image as the native compiler. Separate `-phases.json` files record 13 profiled pairs. Entry counts come from separate execution profiles.

| File prefix | Trial | Interpreted entries | Elapsed medians, ms | Faster pairs | Median paired saving, ms |
|---|---|---:|---:|---:|---:|
| `c-integer-specifier` | Recognize a single signed, unsigned or int specifier before an ordinary identifier | 1,941,555 → 1,919,815 | 573.74 → 546.57 | 4/15 | −55.88 |
| `c-leaf-scan` | Reuse the numeric entry check during reachability and static data collection | 1,941,486 → 1,890,286 | 595.30 → 464.48 | 6/15 | −16.84 |
| `c-integer-leaf` | Both changes in one checkout | 1,941,486 → 1,868,546 | 268.14 → 275.06 | 6/15 | −5.11 |

The declaration trial reduced median parsing time from 72.15 to 61.11 ms. A further 27 profiles in `c-integer-specifier-confirm.json` showed a smaller change from 38.02 to 35.82 ms. `parse_share` is the fraction of total profiled time in the parser. The leaf trial reduced preparation time in all 13 pairs from 7.67 to 4.42 ms at the median. It retained traversal for possible reserved parameter names and rechecked the final direct call count before choosing the entry signature.

The phase savings did not hold up in full launches. `c-integer-leaf-confirm.json` records 31 more alternating launch pairs. The combined trial took 396.96 ms versus 344.22 ms for the reference and lost 23 pairs. The paired median increased by 16.66 ms. Both source changes were discarded.

### Untagged registers and machine code

`untagged-self-build.json` times the 67-source portable compiler building itself with `ZIRAN_HOT_CODE=0`. Two alternating pairs ran on logical CPU 23 while other work kept the load average near 24. Both runners used the same compiler image and wrote identical files. The runner before the change took 19.07 and 20.17 seconds. The runner that keeps typed values in untagged registers and writes x86-64 code for them took 4.02 and 3.82 seconds. The means are 19.62 and 3.92 seconds, a factor of 5.0.

`self-build-67.json` records 84.91 seconds for the first portable self-build. That run used an earlier compiler image and earlier sources, so the factor of 21.7 against it includes every change since.

`loops` holds one run of small TypeScript loops on each runner. Recursion, bit operations and floating-point loops ran 5 to 15 times as fast. The plain sum took 7.7 instead of 6.7 ms, because its loop already ran as a whole.

### Header stamps at launch

The launcher used to read every header below `src` and `modules/host` for each program with a native library, which includes the portable compiler. It now keeps the resulting key with the files' sizes and times and reads them again only after a change. Step timings with `strace --seccomp-bpf` put this work at about 30 ms before and 5 to 8 ms after.

`header-stamps-launch.json` and `header-stamps-repeat.json` each record 25 rounds of `paired.py --additional --case calls-2048 --rounds 25` on logical CPU 9 with `ZIRAN_HOT_CODE=0`, runtime 4d41f61 and a compiler image from sources 3dbea5d. The portable compiler took 147.21 and 150.55 ms at the median from launch to exit, with one-minute load averages of 17.7 and 16.9. 23 and 24 of the 25 rounds were below 200 ms. The slowest round of each series, 1,296 and 1,064 ms, also filled the empty caches. There is no paired baseline for these two series. On the same day, before this change and at a load average near 32, three series had medians of 250.77, 176.45 and 255.92 ms.

### Machine code kept between launches

The runner keeps the machine code of large images in the compiler cache, so the next launch neither decodes nor compiles those functions. The launcher reads and hashes the image once and remembers its library references. `ZIRAN_HOT_CODE=0` turns off the separate compiled libraries, not this cache. `ZIRAN_KEEP_CODE=0` turns this cache off.

`kept-code.json` and `kept-code-additional.json` record 25 rounds of `paired.py --all-hosts --rounds 25`, the second with `--additional`, on logical CPUs 9 and 13 with `ZIRAN_HOT_CODE=0`. The one-minute load averages were 31.4 to 28.2 and 51.7 to 44.9. The portable compiler's medians in milliseconds, from launch to exit:

| Input | Portable compiler |
| --- | ---: |
| `loop` | 51.2 |
| `chain` | 52.3 |
| `hello` | 53.2 |
| `metadata` | 59.4 |
| `calls-512` | 63.0 |
| `fixture` | 68.7 |
| `calls-2048` | 89.1 |
| `checker` | 91.8 |

The geometric mean of the medians is 64.5 ms. For the other compilers it is 6.8 (Ziran), 8.8 (FTLC), 2.3 (TCC), 46.9 (Clang) and 41.8 (GCC). 198 of the 200 portable builds took less than 200 ms. The other two, 1,074 and 1,661 ms, came first in each series and filled the empty cache. The inputs repeat, so nearly all functions that a round needs were kept by an earlier round.

`fixture.c` is a fixed copy of the C99 test from before it gained braced scalars, which one of the compared compilers rejects. It is the same file that the earlier results used.

The next change keeps the code of module initializers too. The portable compiler has 67 of them with 84,015 instructions, mostly string and pointer data, and decoded them all at each launch. Generic steps carry their instruction, so they no longer need the decoded function. The runner also takes memory in larger steps.

30 counted rounds per input alternated the runners before and after on logical CPU 9 with the image open and no launcher. Both wrote identical files. Median CPU time fell from 41.3 to 34.3 ms for `hello`, 51.2 to 44.0 for `fixture`, 93.9 to 87.5 for `checker` and 73.2 to 68.1 for `calls-2048`. Two more rounds before them filled the caches.

`kept-initializers.json` and `kept-initializers-additional.json` repeat the full comparison with a new compiler image. The geometric mean for the portable compiler was 61.9 ms and 198 of 200 builds took less than 200 ms. Other work slowed the machine more than in the series above: Clang went from 46.9 to 60.6 ms and GCC from 41.8 to 50.0. Do not compare the two series directly.
