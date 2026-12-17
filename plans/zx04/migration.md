# ZX04 migration measurements

The [15:22 UTC Shovey batch](suites/shovey-scalar.md) measured a 1.976×
rendered speedup. ZX04 missed 2× by 8.218 ms. The unrendered replay still
favors LÖVE. Moves took 121.059 ms on ZX04 and 33.508 ms on LÖVE. The
[isolated classifier comparison](suites/scalar-calls.md) and the
[14:16 UTC batch](suites/shovey.md) separate the controlled CPU measurement
from the earlier end-to-end results.

## Suite coverage

The [report index](suites/run-status.json) lists each measured input by file
and SHA-256. The [initial checks](suites/migration-validation.json) identify
the preflight tools. Individual runs span different revisions and machines.
Use the paired measurements in each report for speed comparisons.

The [core run](suites/core.json) measured nine clients through the portable
interpreter. Every Linux image matched its Chromium build byte for byte.
All 19 module revisions stayed fixed and their working trees were clean at
the final check. Two earlier runs failed those checks. The [Three rerun](suites/three.json)
passed state and pixel checks for both scenes after the earlier memory error.
The [typed measurements](suites/typed.md) separate compiler and native backend
changes. In the [162-case comparison](suites/cleverwasm.md), cleverWASM won
all 65 valid pairs. On the original 60 workloads, the geometric mean of the
ZX-to-cleverWASM time ratios fell from 551.59× to 474.06×. The [memory and
rounding checks](suites/wasm-memory.md) use later builds on a subset. The
[paired follow-up](suites/wasm-views.md) reduced the gap from 641.12× to
312.03× on 15 shared cases. cleverWASM still won all 16 completed cases.
The [21-case run](suites/wasm-core.md) brought the ratio on the ten core
workloads from 254.56× in the full run to 92.25×. All 21 results matched,
including eleven former misses. cleverWASM remained faster on each one.

Across the same 65 paired inputs, the geometric mean of ZX04 to cleverWASM
median ratios went from 509.43× to [277.79×](suites/cleverwasm-recheck.md),
[238.06×](suites/cleverwasm-wide.md) and then
[211.93×](suites/cleverwasm-returns.md). All 65 still favored
cleverWASM. That fixed comparison excluded 97 inputs. The [64-bit local
integer experiment](suites/wide-locals.md) compares two ZX04 builds on three
of those workloads separately. A follow-up on [small C99 helpers](suites/wide-returns.md)
reduced xxHash64 allocations from 2,621,842 to 290 per eight-call process.
The compiler kept the original code for the other three programs.
A [separate comparison](suites/cleverwasm-expanded.md) keeps those 65 pairs
and adds eleven newly validated inputs. On the additional eleven alone, the
geometric mean was 225.21×. Another 86 inputs remain unpaired.
A [separate compiler comparison](suites/wide-arguments.md) changed how private
C99 functions receive 64-bit arguments. Warm medians fell 29.5% for 128-bit
division and 14.6% for 256-bit arithmetic. Both controls kept identical code.

## Earlier batch at 13:21 UTC

On 16 December 2026, Shovey 0.6.180 finished the rendered Linux test in
**1.312 s on ZX04 and 2.483 s on stock LÖVE 11.5 with LuaJIT**. The 1.89×
ratio misses the 2× target by 70.683 ms. One of seven pairs reached 2×.
The 176-level test still favors LÖVE. These results come from a development
checkout with local SDK changes. The [full report](https://git.waozi.xyz/ziran/ziran/raw/commit/5ab6a72a61e0df912950e96d98dc25b964f4eec2/site/assets/shovey-benchmarks-linux.json)
records the input hashes, revisions, build, environment and all 26 metrics.

## Separate the workloads

All figures below are medians in milliseconds. A smaller value is better.

| Workload | ZX04 LLVM AOT | LÖVE with LuaJIT |
| --- | ---: | ---: |
| Launch to exit, rendered | 1,312.062 | 2,482.758 |
| First completed draw | 514.904 | 709.290 |
| Game load | 207.332 | 175.050 |
| Save writes summed per run | 13.041 | 582.569 |
| Launch to exit minus each run's writes | 1,301.681 | 1,900.189 |
| All 176 levels, no rendering or saves | 765.794 | 438.061 |

Subtracting each run's measured writes gives a 1.46× ratio. Loading, drawing
and save timings overlap with the process measurement. Comparing scores
across days also mixes changes in disk latency, host load and builds.

The [separate timed replay](https://git.waozi.xyz/ziran/ziran/raw/commit/5ab6a72a61e0df912950e96d98dc25b964f4eec2/site/assets/shovey-phases-linux.json) references
the full report by SHA-256. All 14 replays matched all 176 final boards.

| Phase | ZX04 | LÖVE with LuaJIT |
| --- | ---: | ---: |
| Board setup | 92.956 | 19.780 |
| 25,792 actions | 314.413 | 57.400 |
| Encode final boards | 108.183 | 15.299 |
| Print | 1.583 | 0.955 |
| Remaining work including launch and exit | 259.353 | 386.976 |
| Total with probes | 775.357 | 481.325 |

Move processing has the largest gap at 257 ms. The next candidates are
repeated rule lookups, short loops and the board reads shared by setup and
encoding. The rendered diagnostic collected 200 launch-thread CPU samples
with 616 overruns. That sample is too sparse to assign precise costs to
individual helpers.

### What executed

The separate execution profile counts root-runtime closure entries. Matching
function IDs to the instrumented image's module table gives the following
breakdown. `package://` identifies dependencies and `bench/` identifies the
harness. No interpreted entries were observed. Unentered bodies, host work
and native provider calls are outside this proof of execution.

| Source | Linked bodies | Distinct compiled bodies entered | Compiled entries |
| --- | ---: | ---: | ---: |
| Shovey | 1,095 | 427 | 446,825 |
| Dependencies | 1,778 | 246 | 12,424 |
| Harness | 28 | 28 | 4,499 |

## Isolated migration comparison

[Raw samples and artifact hashes](migration-samples.json) cover the same Lua
rules replay on CPU 31. One warm-up round preceded seven measured rounds in
alternating order. Each process verified the digest of all 176 output rows.
Wall time includes launch and exit. Phase timers use `os.clock` and exclude
rendering, audio and saves. Both AOT builds use LLVM. This measures combined
runtime, compiler and image changes. It cannot isolate the effect of packing
instruction headers on execution time.

| Build | Wall ms | Setup CPU ms | Actions CPU ms | Encode CPU ms |
| --- | ---: | ---: | ---: | ---: |
| ZX03 portable | 1,173.276 | 190.881 | 691.159 | 215.864 |
| ZX04 portable | 911.091 | 189.422 | 435.167 | 212.265 |
| ZX03 LLVM AOT | 937.262 | 131.393 | 598.194 | 147.199 |
| ZX04 LLVM AOT | 553.770 | 94.393 | 297.211 | 103.902 |

The replay image fell from 557,948 to 380,708 bytes (31.8%). The decoded
graph retained 7 modules, 128 functions, 2,174 blocks and 22,155 instructions.
Both readers accepted the [reference library](image.md#reference-vector) and
operand counts 65,534 through 65,536. Both rejected the same 20 negative
cases including the previous format. Rebuild older images from source.

For reproduction, use the [Shovey harness](../../tests/benchmarks/applications/shovey/README.md)
with `--zx04-aot --campaign --cpu-profile --runs 7 --keep`, then run `phases.py`
with the report and retained scratch directory. Keep both players on the same
filesystem. Measure the rendered target independently of the rules replay.

## Avoiding a redundant loop plan

After a batch leaves one iteration for the compiled body, the next jump can
skip planning once. Polling and the ordinary loop condition still run. The
[paired replay samples](migration-samples.json) under `backedge` use the same
LLVM IR and compiler flags with the original host (`control`) and this change
(`alt`). Excluding the first warmup pair, seven pairs on CPU 31 gave median
move CPU times of 299.500 and 235.756 ms (21.3% less) and process times of
553.313 and 489.026 ms. All 176 final boards matched. This measures isolated
game logic and leaves the rendered launch-to-exit target open.

## Native word operations

In a separate Linux x86-64 diagnostic using the pinned `core/memscan` input,
148 of 434 sampled instructions landed in `zx_op_BINARY` or `zx_binary_special`.
The ZX04 package ran the guest body 243 times with zero interpreted entries.
AOT previously called the generic helper even when both operands of a shift,
mask, OR or XOR were numbers. The LLVM emitter now checks the numeric tags and
signed 64-bit conversion interval, truncates the result to 32 bits and masks
shift counts. Dynamic coercions, BigInts, nonfinite inputs and numbers outside
the interval retain their existing semantics.

Six alternating pairs on CPU 31 used one identical ZX04 image and runner.
Each process made three warmup calls and 240 measured calls, always returning
1,830,324,660. The median of process medians fell from 7.210 to 5.689 ms
(21.1% less). The native library grew from 80,728 to 88,920 bytes. The
[process medians and hashes](migration-samples.json) are under `memscan`.
This diagnostic uses longer batches than the published comparison. It cannot
be used to infer a new whole-suite ratio. The portable and AOT results both
matched Node across 4,091 output lines covering fractional operands, shift
boundaries, integer limits, infinities, NaN, BigInts and coercion side effects.

## Repeated Lua predicate inputs

In the 176-level rules replay, 3,922,851 of 6,338,900 slots examined by
counted predicate scans repeated the previous input. After a validated cache
hit, the read-only loop can advance over identical numbers. A different bit
pattern, including the sign of zero, requires a fresh check. Holes, uncached
values and nonnumeric slots still end the batch.

The [16 alternating pairs](migration-samples.json) under `predicate_scan`
used the same ZX04 image and native library on CPU 31. Only the runner changed.
After one warmup pair, median move CPU time fell from 119.073 to 116.809 ms
(15 of 16 pairs faster). Median process CPU time fell from 243.349 to
239.476 ms (14 of 16 faster). All 176 final boards matched in every process.
A separate profile recorded 1,184,066 compiled entries across 99 guest bodies
and zero interpreted entries. The rendered 2× target remains open.

## Private C99 return words

A small static C99 helper can return the low word directly and write the
high word to a single array owned by its caller. The caller reads it before
another call can overwrite it. The compiler requires a single bounded return
expression and the [private argument checks](suites/wide-arguments.md).
Callbacks and externally visible functions retain their original signatures.

| Workload | Warm median ms | p95 ms | Objects per eight calls |
| --- | ---: | ---: | ---: |
| 128-bit division | 371.287 → 264.135 | 1127.791 → 968.623 | 5,279,524 → 636 |
| 256-bit arithmetic | 58.718 → 47.492 | 96.920 → 89.988 | 864,536 → 480 |

Both programs improved in all four alternating pairs on CPU 31. Each process
made three warmup calls and five measured calls. Separate profiles recorded
11,855,038 compiled entries across 56 guest bodies in total per build, with
zero interpreted entries. The 128-bit native library grew by 4,096 bytes and
the 256-bit library shrank by the same amount.

The [samples and hashes](migration-samples.json) under `private_results`
compare the previous argument optimization with an isolated change to C99
lowering. The final eligibility checks and the checkout build produced the
same four ZX04 images as the experiment. The two changed programs passed
all eight calls again. The xxHash64 and base64 images matched the control
byte for byte. The earlier suite comparison with cleverWASM remains separate.

Run `node tests/coverage/behavior/wide_locals.mjs` to check the three executors,
including nested calls and callbacks. The private result loop allocated 30
objects at both one and 4,097 iterations.

## C99 shifts by 32 bits

For a 64-bit integer shifted by a constant 32, the compiler moves one word
and fills the other with zero or the sign bit. It evaluates the input once.
`node tests/coverage/behavior/wide_locals.mjs` checks both signs, an unsigned
wide shift count and post-increment on all three executors.

| Workload | Warm median ms | p95 ms | ZX04 bytes saved |
| --- | ---: | ---: | ---: |
| 128-bit division | 261.884 → 259.397 | 966.669 → 969.740 | 2,680 |
| 256-bit arithmetic | 46.282 → 45.256 | 88.469 → 88.185 | 1,864 |
| xxHash64 | 95.002 → 90.117 | 97.727 → 91.050 | 3,432 |

These checkout measurements compare against the private return convention
above. All three medians improved in each of four alternating pairs on CPU 31.
Each process made three warmup calls and five measured calls. All outputs
matched. The 128-bit p95 rose 0.32%. Its median gain varied from 8.84% in
the isolated run to 0.95% here, with identical native library hashes.

The [samples and hashes](migration-samples.json) under `word_shifts` include
both runs. The checkout reproduced all four experiment images. The base64
image was unchanged from the control. Separate profiles of the three changed
programs recorded 11,855,119 compiled entries across 69 guest bodies per build,
zero interpreted entries and identical allocation counts. Host execution is
excluded.
