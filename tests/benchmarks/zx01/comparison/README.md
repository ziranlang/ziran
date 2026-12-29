# Current ZX01 comparison contracts

`run.py` builds fresh, small programs in the normal SDK `build/` directory.
It never rebuilds the shared SDK, downloads another runtime or uses an older
compiler. Default discovery performs no compilation or timing. `--references`
builds native C, actual V8 WebAssembly through Node, JVM and installed LuaJIT
references. The LuaJIT participant uses the installed CLI when present;
on this host its explicitly identified minimal C embedding links the actual
installed LuaJIT library. Its host source, flags, executable and ELF library
closure are recorded. It is not a stock LuaJIT CLI startup measurement.

| Contract | Definition | C | ZX01 | Uxn | V8/Node Wasm | Lua | LuaJIT | JVM | Dis |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Hello | Exact `Hello, world!` plus LF | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| Integer | Masked 16-bit affine sequence and sum | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| Float | Exact dyadic f64 additions, integer eighths oracle | implemented | gated | — | implemented | source | implemented | implemented | — |
| Control | Conditional add/subtract modulo 65536 | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| Calls | Recursive Fibonacci 10, 11, 12 | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| Strings | Scan 13 ASCII bytes/code units, sum modulo 65536 | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| Collections | Write/read 256 indexed values | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| I/O | Sum 4096 stdin bytes, exact decimal stdout | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| Allocation | Allocate/populate/reduce 256-element storage per round | implemented | gated | implemented | implemented | source | implemented | implemented | — |
| Uxn scalar | Existing 60,000-round 16-bit xorshift, exact hex stdout | implemented | gated | implemented | implemented | — | implemented | implemented | — |

This table describes implemented contracts, not measured performance. The JSON
cells carry the actual status and reason. Gated means a coordinated current
SDK build receipt is required. A dash means no equivalent implementation in
this harness, not that the runtime cannot implement it. Lua CLI and Dis tools
are absent from this host's PATH; LuaJIT's installed library is available.
No score is imputed for an unsupported, failed, unavailable or unmeasured cell.
The Uxn sources, tool manifest and pinned primary upstream provenance are
reused read-only from `../uxn`; all ROMs are assembled fresh and checked.

## Run and provenance

Run plain commands through the managed desktop command tool in the canonical
checkout. Light reference checks need no timing slot:

```sh
python3 -B tests/benchmarks/zx01/comparison/run.py --references --output build/zx01-comparison-reference.json
python3 -B tests/benchmarks/zx01/comparison/test_runner.py
python3 -B tests/benchmarks/zx01/comparison/check_uxn.py --output build/zx01-comparison-uxn-validation.json
npm run format:check -- tests/benchmarks/zx01/comparison
```

The runner refuses an existing output. A final reviewed JSON belongs in
`tests/benchmarks/suites/`; do not overwrite an earlier measured capture.
The first build, output-validation or timed-process failure stops the capture.
Its partial JSON retains diagnostics and any samples already collected, with
an explicit invalid-comparison status; no Markdown report is generated.
For current ZX correctness, pass `--current-sdk build/zx01-comparison-sdk.json`.
The coordinator supplies that receipt after building the current tree. It has
`build_commands` (including actual build flags), `source_sha256` (path/hash map)
and `artifact_sha256` (path/hash map). It must cover all current `.c`, `.h`,
`.def` files under `src/compiler`, `src/zx`, `zx-runtime`, plus `Makefile` and
`tools/compiler-cache.py`, and both `build/ziran-compile` and `build/zx-core`.
The runner verifies the receipt at entry and exit. A receipt pins identity;
the coordinator's successful build is the evidence that binaries match sources.
`freeze_sdk.py` produces that identity receipt after the coordinator confirms
build IDs. It scans the compiler and core preprocessor dependency closures,
including module/PCRE headers, and records the current expanded compiler recipe.
Supply the actual compiler command with `--compiler-command`; if the exact
invocation environment was not retained, state that limitation explicitly.
It never rebuilds the SDK. Its required arguments are `--compiler-build-id`,
`--core-build-id`, `--compiler-command` and `--output`.
An optional `--compiler-verification-id` identifies a separate functional gate,
which is not evidence that the gate built the compiler. The known preceding
root build and current expanded recipe can be recorded while the exact final
compiler invocation environment remains unknown; do not infer it from a test.

After Breeze and the parent release the shared build/timing budget, coordinate
an allowed CPU. Run only one timed suite at a time:

```sh
python3 -B tests/benchmarks/zx01/comparison/run.py --current-sdk build/zx01-comparison-sdk.json --conditions build/zx01-comparison-conditions.json --cpu "$CPU" --pairs 32 --output tests/benchmarks/suites/zx01-comparison.json
```

Add `--markdown tests/benchmarks/suites/zx01-comparison.md` to generate a concise
size/capability summary from the same verified capture.

All process samples are retained. Runtime order rotates and reverses across
pairs. One untimed validation precedes sampling. Each sample rechecks stdout,
stderr framing and exit status. There is no outlier removal or global page-cache
flush. Median averages the middle two observations for an even count; p95 uses
nearest rank `ceil(.95*n)`. Peak RSS summaries use the same definitions on
Linux child `wait4.ru_maxrss` (KiB), including the maximum; allocation counts
remain unmeasured. No confidence interval or statistical significance is claimed.
The JSON records the 30-second per-command timeout, serial timed processes,
CPU affinity and launcher binary identity. No additional hard memory cap is
imposed; the managed host memory budget still applies.
The coordinator conditions JSON records the slot grants, other known work and
any `profile_pids`. Available memory, aggregate Linux PSI, actual affinity and
the named profile processes are observed at timing start/end. CPU affinity
does not establish an idle or exclusive host; scope conclusions to the recorded
state.

The [32-pair capture](../../suites/zx01-comparison.md) on 21 December 2026
contains 54 verified cells and 3456 raw process samples. Its measured interval
was 03:02:24.157104–03:03:26.006586 UTC. Existing mining and service load
continued, including mining threads on CPU 0 and its SMT sibling CPU 16;
Photos functional checks, Harmony backend-only installation and Breeze release
reproduction activity were allowed concurrently. The initial load average was
29.86. This was a loaded shared host, with no idle-machine or global exclusivity
claim. In 107 of 108 cell variants, p95 was at least 1.5 times the median.
That ratio is a descriptive variability flag, not a significance test.

After capture, the coordinator reported an unpinned two-job native build at
approximately 03:01:40–03:02:00 UTC and a single-thread run at approximately
03:02:00–03:02:25 UTC in the Lua worker. The build may have overlapped
preparation, and the run may have overlapped the very beginning of the measured
interval. No particular sample is attributed to that activity. The raw capture
is unchanged; no samples were removed and timing was not rerun.

The zero-round variant includes initialization, loading, output and shutdown.
Hello and I/O perform the same full operation in both variants; their startup
row is a repeat of that operation, not a separate empty-host baseline.
Launch-to-exit uses monotonic time from fork/exec through wait4. CPU time has
microsecond resolution. Throughput is explicitly launch-inclusive rounds/second,
not a warm export-call rate. Compilation is outside these intervals and exact
build commands are recorded; build time is not measured here. Validation/loading
and execution-only time are unmeasured in this harness; real loader and warm
Wasm export measurements remain in their original suites.

## Interpretation limits

File bytes and deterministic gzip level 9 (empty filename, mtime zero, recorded
zlib version) describe each artifact separately. C, ZX, Wasm, JVM and Lua all
receive the same case and round count as source constants, allowing each
compiler/JIT to specialize. The C template retains all cases as source
conditionals using `BENCH_CASE`, which the runner specializes before compilation.
Compiler dead-code elimination therefore affects which unused branches and
functions remain and contributes to artifact size. JVM and Lua templates retain
all workload branches;
dead-code removal depends on their compiler/JIT. The files are the actual
program sizes, not claims about each system's smallest possible Hello.
Hello has dedicated minimal source in every participant, so its size does not
include the other benchmark contracts. C's executable footprint includes its
Hello program; it has no separately measured VM executable.
Node's JS host is a separate dependency,
included by source fingerprint, and performs Wasm loading, instantiation and
formatting. Its startup includes Node and V8. C is independently checked against
Python; optimized native C is a reference, not a portability or UI equivalent.

Runtime executables and their `ldd` closures are separate from portable image
bytes. `ldd` omits dynamically opened libraries, Java class modules, runtime data
and caches; complete installed footprints remain unmeasured. Sizes are not
summed across participants or described as complete distributions. Interpreters,
JITs, compilers and native optimizers may eliminate work. Source allocation
lifecycles differ (C free versus GC); correct output does not prove allocation
counts or object layouts. ASCII scanning does not establish Unicode string
semantics. Fixed indexed arrays/tables do not establish general collection parity.
I/O buffering and syscall counts differ; only byte-stream results are matched.
The Wasm Hello guest writes characters through explicit imported `putchar`;
the I/O guest calls imported `getchar` over the Node host's captured stdin bytes.
These are small, declared host contracts, not WASI or a replacement runtime.
The Uxn programs are handwritten Uxntal using the pinned official assembler
and CLI. Integer and control arithmetic wraps at 16 bits. The calls case
executes recursive Fibonacci, the ASCII case loads all thirteen bytes each
round, and the indexed case writes and reads 256 values in fresh zeroed RAM
at `8000..81ff`. Its slots are 16 bits; C/JVM use their declared integer widths
and Lua uses table values. Matching value semantics do not imply identical
storage layout or memory traffic. The allocation case uses a LIFO arena in Uxn RAM and
one guest stack frame per call in freestanding Wasm. Each round acquires
256 slots, writes them all, reads them back and releases the frame. The
contract measures the complete operation, without assuming a libc heap.
Uxn has no f64 instruction for the floating-point contract.

The scalar case uses the original C and Uxntal programs and their independent
Python oracle. Wasm emits hex digits through `putchar`, LuaJIT uses its bit
library and Java masks each shift to 16 bits. All participants must print
`00010000` at startup and `6a3c1477` after 60,000 rounds, followed by LF.
The scalar checks run even if the official Uxn tools are unavailable on a
host, with the Uxn cell explicitly marked unavailable in that case.

`check_uxn.py` builds fresh ROMs and native C references, then checks both against
the independent Python oracle for rounds 0, 1, 2, 3, 7, 31, 255, 256, 257, 513
and 2000. It also checks both I/O variants with empty input, NUL, `ff`, newlines,
all byte values and the full 4096-byte input. All 78 triples must match exact
stdout, empty stderr and exit zero. The JSON preserves input, tool, source and
artifact hashes, build commands and reference outputs; it contains no timings.
Its output must not already exist. A saved pass identifies its exact source
snapshot, rather than certifying later edits.
The [untimed verification record](../../suites/zx01-comparison-uxn-validation.json)
retains the original 67 checks separately from process timing captures.

The pinned [primary CLI source](https://git.sr.ht/~rabbits/uxncli/tree/8cfc77a7f9d1bfbb2ed74354a5412c9b7f0e21eb/item/src/uxncli.c)
defines console type 1 for stdin bytes and type 4 for the end event. The Uxn
I/O callback sums only actual stdin events and prints on the end event;
the CLI's synthetic terminal newline is excluded. Output uses device `18`
and successful exit uses system device `0f`. The Hello program performs the
same output and successful exit as compiled C. The official CLI flushes each
console output byte, so buffering costs differ from the other participants.

`saved_evidence` links and hashes the actual existing production/load, Uxn,
core, typed, cleverWASM, UI and application records. It explicitly labels them
saved, not rerun or certified current. Their timestamps, source fingerprints,
raw samples and contracts remain authoritative only for their original capture.
UI frames and gameplay are not synthesized for Uxn, JVM, Dis, Lua or Wasm.
No site content is changed or deployed by this harness.

## Linux interpreter comparison

From the SDK root, compare the installed host with a freshly built runner.

```sh
python3 tests/benchmarks/zx01/comparison/linux_interpreter.py --build --runs 11 ~/.local/bin/zx zx-runner/build/ziran-run
```

Each pair runs the same ZX image in alternating order. The columns follow
command-line order and report median elapsed milliseconds including launch.
Every run must match native C output. Omit `--build` to reuse those images
when testing an installation. The `reduction_edges` case checks unsigned
wraparound, batch boundaries, varying divisors and rounding-sensitive sums.
It also varies which branch runs on the last iteration, skips selected
updates and checks masks and accumulators that depend on earlier results.
The six longer cases measure individual workloads, not overall app latency.

## Paired Linux comparison with LuaJIT

Choose an available CPU and a new output path. Run from the SDK root with
LuaJIT development files available through `pkg-config`.

```sh
make -j1 runner-core build/ziran-compile
python3 -B tests/benchmarks/zx01/comparison/linux_luajit.py --pairs 96 --cpu 7 --output tests/benchmarks/suites/zx01-linux-luajit-local.json
```

The runner times fresh processes from fork through wait4, alternating which
runtime goes first. It checks each result against Python and native C. The
LuaJIT side uses `luajit-host.c` and the installed library. On x86-64 GNU/Linux
the headless ZX core uses static PIE to reduce startup time. This increases
executable size, and dynamically loading ICU requires matching glibc libraries.

The `zx01-linux-luajit.json` and `zx01-linux-luajit-repeat.json` captures in
`tests/benchmarks/suites/` preserve individual nanosecond samples on CPUs 7
and 18. The compiler changed between runs, but all ten ZX images, Lua sources,
ZX core, LuaJIT host and timer had identical hashes across runs. Compare
medians within each capture because background load varied. These focused
runs leave the historical multi-runtime results intact.

The `zx01-linux-luajit-vector.json` and `zx01-linux-luajit-vector-repeat.json`
runs use the four-word fill and sum implementation in `zx-runtime` d127532
on CPUs 7 and 18 respectively. Each uses 96 pairs per case. The SDK compiler
changed since the earlier captures, producing different ZX images for nine
cases. Compare ZX01 with LuaJIT within each run. Differences from the earlier
captures include both build changes and host load.
