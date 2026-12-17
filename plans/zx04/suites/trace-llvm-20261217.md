# Optional LLVM scalar-loop compilation, 17 December 2026

The optional Linux scalar-loop compiler now uses the existing host LLVM/MCJIT
library. The hand-written x86 machine-code emitter is removed. Portable execution
starts immediately and remains the default. This is a compiler-backend change,
not a new Shovey result, a JavaScript-engine comparison, or an Android release.

A later [captured Map admission change](trace-map-20261217.md) verifies actual
native entries in a separate unchanged Map consumer. The frozen backend
comparison and its unresolved short-program regressions below remain separate.

The replacement is **not a measured performance improvement on short programs**.
The full unchanged six Python sources were compared in seven alternating pairs
of complete fresh processes against the frozen previous emitter. Timings include
plugin loading, execution, output capture, compilation and joined shutdown.
Separate portable controls and execution/heap profiles are retained. Every
launch must match CPython exactly and every frozen input must remain unchanged.

The [complete evidence JSON](trace-llvm-20261217.json) preserves both comparison
batches, before/after source manifests, all raw pairs, semantic failures, safety
results, actual native counters and managed command IDs. The final helper
handoff is included by exact hash, as are the failed short replay and all
seven full semantic reference comparisons.

## Runtime ownership and limits

Explicit `ZIRAN_ZX04_JIT=1` or `profile` validates the actual compiler library
with `dlopen` and `dlsym` before execution. An absent or invalid plugin is an
error. Portable launches do not load either the optional plugin or LLVM.
The launcher builds the optional library only when that mode is requested.

A hot admitted trace emits at most two bounded immutable LLVM IR strings: the
ordinary scalar entry and an eligible two-limb accumulation entry. One
low-priority worker per explicitly enabled runtime performs LLVM compilation.
The worker owns neither a VM pointer nor a live frame, plan or heap reference.
The runtime checks all ordinary trace guards before publishing or entering ready
code. While compilation is pending, existing portable batching continues.

Attempts remain bounded at 32 per runtime. Each trace's ordinary and wide native
text together must fit 4,096 bytes. The shared LLVM allocator independently
bounds an individual compilation reservation at 256 KiB and 32 sections, seals
text RX and data read-only, trims unused pages, and disposes the engine/context.
The runtime retains the compiler library while its generated code can execute.

Retirement cancels an unpublished job and drops its runtime reference without
waiting for compilation. Jobs and the worker use reference-counted lifetimes;
slot replacement cannot publish an older job into the replacement slot. CLI
shutdown joins the final worker and drains completed results before process exit.
Compiler errors survive trace retirement and are consumed at shutdown. The
`compile_ns` counter sums completed worker spans, including cancelled jobs;
plugin loading and main-thread IR preparation are outside that counter but
inside every complete-process timing. It is not a timer for all compilation
startup work and is not directly equivalent to the retired emitter timer. A
completed but unentered native body is not counted as executed native code.

## Verification and unresolved scope

The direct generated-ABI regression passed 68,885 assertions, 34 independent
numeric/alias/replay plans and 34,314 actual native entries. It covers finite
bits and signed zero, NaN behavior, arithmetic guards, conversions, bit/shift
operations, floor/remainder distinctions, parallel carried copies, repeated live
aliased slots and restoration of the final write, filtered appends, row writes,
positive/negative wide accumulation and retirement. Two additional deterministic
lifetime checks compile through the actual LLVM library while the original
runtime and plan pages are inaccessible; they verify cancellation before ready,
publication after readiness, retirement, joined shutdown and worker references
returning to their baseline. This direct harness bypasses frontend recognition
and does not establish that every corresponding source fixture entered native.

The existing downloaded-guest suite also passed a fresh build, behavior checks,
12 live replacements, pressure cancellation, and suspended-native resume/discard
retirement with the changed shared LLVM pass pipeline. This is Linux local
verification. Its one behavior pair is a correctness check, not a new performance
score or physical-device proof.

The full Lua debug-hook and forced-GC caller matches the actual stock LuaJIT
library and portable ZX04 exactly, and enters LLVM loops in both profiled runs.
The hook fixture disables stock LuaJIT machine tracing only while the line hook
is active, so the reference engine exposes those events; it restores tracing
after the hook. No replacement Lua engine is used.

Known admission failures remain visible. Current Python dictionary get/set
routes through the rich C99 dictionary adapter: its current graph uses
`MEMBER` (selector 26) and generic calls, not the historical raw-map get/store
guards. Current Python method/callee fixtures and generic JavaScript Map/method
calls also produce zero attempts in these tests. Both the previous emitter and
LLVM show the Python dictionary limitation. Their exact output checks pass,
but required native-entry assertions remain failing; they are not compiled
alias/effect proof. Native code for these operations is independently checked
only through the direct planned harness. Rich-key hashing, equality callbacks,
foreign mutation and dictionary mirror synchronization were not bypassed.

The original short replay fixture reported one compilation attempt, no published
code and no native entries. Its failed required-native assertion is retained;
the profile does not identify the exact reason that result was not published.
The longer same-function readiness replay is reported separately with its own
hashes and actual entries.

## Performance evidence

The earlier synchronous LLVM candidate compiled and entered the first three
full Python sources, but increased their complete-process medians from about
4–6 ms to 17–19 ms. The asynchronous candidate retains complete shutdown costs;
short sources can compile without entering native code. Neither table measures
steady-state native loop throughput. The remaining three sources did not admit
native loops in either backend, so their ratios also cannot establish native
execution speed.

The new full seven-pair comparison produced these complete-process medians:

| Full source | Previous native mode, ms | LLVM native mode, ms | LLVM / previous |
| --- | ---: | ---: | ---: |
| batches | 4.978850 | 16.425354 | 3.299026× |
| selection | 6.093113 | 16.116962 | 2.645111× |
| reduction | 4.329169 | 16.484144 | 3.807692× |
| frequencies | 4955.360479 | 4930.886093 | 0.995061× |
| text | 372.011763 | 376.283303 | 1.011482× |
| methods | 214.330206 | 220.574308 | 1.029133× |

The separate profiled runs recorded **zero LLVM loop entries for all six
sources**. The first three each completed one native compilation; none was
entered in that profile. The previous emitter recorded 79, 21 and 22 loop
entries, respectively. The other three admitted no loop in either backend.
All six recorded zero compiled closure entries: the interpreted closure-entry
counts were 43, 82, 44, 6,360,227, 510,179 and 1,105,073. LLVM loop counters
are separate from closure-entry counters. The complete comparison's peak child
RSS was 107,624 KiB; this aggregate is not a per-case or baseline memory delta.

| Full source | Previous portable mode, ms | Current portable mode, ms |
| --- | ---: | ---: |
| batches | 4.541479 | 4.505319 |
| selection | 6.046032 | 5.922943 |
| reduction | 4.270139 | 4.310520 |
| frequencies | 4976.617544 | 4889.573616 |
| text | 374.236560 | 367.324714 |
| methods | 215.272198 | 214.053305 |

The short cold regression remains an acceptance limitation of explicit native
mode. Small changes in the unentered cases and portable controls do not prove
optimization gains. The mode remains opt-in. No input-latency measurement or
physical-device result was established by these complete CLI process timings.

The full seven-case semantic suite exits with failure because four cases each
fail both required-native entry checks. All seven complete stdout comparisons
still match their independent references in portable and both native-mode
runs. In the same final aggregate, repeated replay enters 190/196 times for
536,368/545,062 iterations, while Lua enters 5/8 times. These counters belong
to those separate semantic runs, not to the six-source timing table.

## Frozen inputs and retained checks

| Input or report | SHA-256 |
| --- | --- |
| Current compiler | `c25f8ed0299a524111060aa2bb0337ff0b4189a41480e6fe3571dc5bd3bdae2b` |
| Current asynchronous runner | `e5b8fe63d9df526e2b36e33316652580469b0231183e7e125b7902fd52a2f5fe` |
| LLVM compiler plugin | `bd541f047b377d7e033a5663916946483c82745f35ddff2f5aa43e11e80b12c9` |
| Fresh Lua/native provider | `369716d2d3d07866018aef74fd7208865d6422541496edb8b1e24ff9607597a3` |
| Previous custom-emitter runner | `c30b929b22f148f76bb2cdb1a57884963371efc9a2e11c54ca135007338ef30f` |
| Synchronous comparison JSON | `9d5b9100b8539871adfe1137ede47dfe1fa60055d0577be2fd67857d1cdf1e9d` |
| Asynchronous comparison JSON | `d90895a86aa0574ff0be2861579ff796617e76f1a51e121f8fce7e60539a90e5` |
| Full semantic report, admission failure | `cb3a89b895085f47b609a39d5dda2c9048665cf48f900c64cee3c400a87c6a5d` |
| Focused safety/loader report, pass | `096023c1cadaaf3c3116e22cf1d595c777c67ff82b7ec46667d616df3663da32` |
| Downloaded-guest regression report, pass | `6d4d4fef5eacd26586fa647edae634be2c9b2b786a16a8995cd81bb476c0d71b` |

The source base at the asynchronous timing capture was
`312fd2e15c6604d81519ac197cd467a8beabcecf` plus the uncommitted owned backend
changes. Build-time base provenance was
`7619585a4f94aac1cdf66183aa711588f6550b83`; the intervening change was planning
documentation. The authoritative build manifest freezes all 633 consumed SDK
source inputs before and after, not just HEAD. The actual compiler, runners,
plugin, images, workload sources and consumed shared libraries are likewise
hashed around the complete comparison. Later unrelated documentation or Three
pin commits do not change that frozen cohort. Four GiB was the admitted memory
allowance, with a separate two-GiB free-memory reserve. Builds and finite timing
runs used the canonical checkout, serial make and the shared benchmark lock.
Displays/session buses were unset and desktop recovery disabled throughout.

The [regression instructions](../../../tests/benchmarks/trace-llvm/README.md)
identify the passing subset and the deliberately retained required-admission
failures. `compile_ns` is a worker-span diagnostic, not full startup cost.
The actual fatal-error child and nine loader controls passed; portable mode
loads neither optional library even with a missing or entry-less override.
No compiler work or diagnostics are excluded from shutdown timing.

See the linked JSON for all pairs, exact source/image/tool/library hashes,
separate entry counts and heap profiles. The unchanged-source comparison is
separate from the semantic tests and from the existing Shovey AOT report. The
last completed Shovey score remains tied to its own frozen inputs; no result
here updates it or establishes gains on another host.
