# ZX03 delivery and acceptance

Part of the [ZX03 design draft](README.md). Track these outcomes separately in
every handoff. A format can be implemented while the backend is incomplete. A
backend can be correct while the production application misses its target.

| Outcome | Evidence required |
| --- | --- |
| Portable program | Each frontend and reusable C99 module survives save, reopen, verify and execution with the same exports, resources and behavior |
| Optimized execution | Generated code, executed function coverage and runtime counters from the packaged artifact identify the work removed |
| Application speed | A valid same-run Linux Shovey comparison meets the launch-to-exit threshold below |
| Deployment | The installed or published artifact identifies the measured revision and tier. Record independently when deployment is requested |

## Why the entire process matters

The [seven-pair Linux report](https://git.waozi.xyz/ziran/ziran/src/commit/d4478f06300502181663b7903552d35cc0492bb1/site/assets/shovey-benchmarks-linux.json)
for Shovey 0.6.179 illustrates the decision. It records dirty Ziran source paths.
Use it for diagnosis and to check the score calculation. Rebuild both participants
for every candidate comparison. Never compare a new candidate to this historical
denominator.

| Median milliseconds | Ziran ZX02 | Stock LÖVE 11.5 with LuaJIT |
| --- | ---: | ---: |
| Launch through exit | 2039.142 | 2144.611 |
| Process CPU across threads | 2455.189 | 1897.248 |
| Solve | 666.709 | 768.500 |
| Solve excluding timed writes | 643.576 | 427.730 |
| Timed checkpoint writes | 23.133 | 321.852 |
| Checkpoint encoding | 167.466 | 37.098 |
| Board reload inside encoding | 88.079 | 8.345 |
| Campaign and atlas JSON during startup | 130.042 | 18.248 |
| Wall time outside the solve interval | 1372.433 | 1392.456 |

Compute each derived quantity within a run before taking its median. Sum move
costs within that run. Encoding includes reload. CPU spans threads. Timers
nest, so adding rows would double-count work. Faster file writes hide slower
work elsewhere in the solve. These observations locate costs but do not
attribute all of them to the VM.

The ratio is **1.051722×**. At that reference speed the allowed Ziran median
would be **1072.3055 ms**. Even removing every millisecond of the solve from
each recorded Ziran run leaves a median of **1372.433 ms**. That is still over
budget. Profile startup, asset loading, draw submission, rendering, result
frames and shutdown alongside game logic. No amount of faster board arithmetic
alone can meet this example's target with the other intervals unchanged.

## Linux Shovey performance contract

Use the [application harness](../../tests/benchmarks/applications/shovey/README.md)
and the [application comparison](https://ziran-lang.org/benchmarks?platform=linux&kind=applications&compare=shovey).
The following command requests seven pairs instead of the harness default of
five and writes a candidate report outside the site. Keep the same scratch
filesystem between comparisons.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 TMPDIR=/mnt/storage/Projects/tmp \
  tests/benchmarks/applications/run --app shovey --platform linux --runs 7 \
  --output /tmp/shovey-candidate.json
```

### Participants and workload

1. Build the current production Ziran player and the stock `love shovey.love` participant from the same Shovey sources, assets and locked services. Stock LÖVE 11.5 runs the original Lua entry, loop, gameplay, rendering, audio and saves in LuaJIT. Its in-process bridge supplies shared services such as Entity and localization. Include bridge startup, CPU, memory and files. Verify LuaJIT is enabled. Do not route game logic through the bridge.
2. The Ziran participant uses the production package's normal execution mode, providers and code-generation options. Its instrumented entry must take the same compilation path as the shipping entry. Bind generated code to the instrumented image digest. A replaced image with stale compiled functions is invalid. Report reference execution, AOT, profile-guided AOT and JIT separately when comparing tiers. Select the production candidate before timing.
3. Use the same host, CPU policy, filesystem, private 1024×1024 display conditions, software GL with two threads, audio settings and no vertical sync. Alternate launch order, Ziran first in odd pairs. Give each process a fresh home, XDG state, save directory and runtime cache. Document OS page-cache conditions. Keep build-time training separate and disclose inputs. Exclude build and private display setup. Include every process cost from launch through clean exit, including verification, runtime compilation, result screen, writes and shutdown.
4. Use normal keyboard events and the authored Classic 1 solution. Decline the update prompt, advance the guide, win and continue for 120 frames after the win. Fix only simulation time at 1/60 s. Measure real wall time. Preserve graphics, input, audio, write frequency, durability, synchronization and result behavior. No game-specific compiler paths, precomputed outcomes, reduced workload, postponed writes past exit or asymmetric instrumentation.
5. Require all 14 runs to pass every harness check with matching keys, level, player cell, win state, moves, frame counts, result view and exact `local.campaign` SHA-256. For 0.6.179 this means 51 moves, cell 226, 176 frames, 75 result frames and 103 checkpoint encodes. The save digest is `0aa0b3750611bb1bdf9d292cc880c5cf31121d1a761f8ba56a256f00c74dedc3`. Validate the authored workload again if the game changes. Version a changed scenario separately. Never weaken parity to accept a faster result.

### Decision procedure

A missing comparison, invalid sample, mismatched work, unknown execution tier or
failed process makes the result **invalid**. Retain all pairs, including slow
ones. Use the fourth sorted launch-to-exit sample on each side. Do not round
before comparison. A valid result below 2× is **missed**, even if a formatted
ratio displays `2.00`. A valid result at or above 2× is **met** for the named
production configuration. A suite average, a solve time, a CPU ratio, a speedup
over an older ZX or the best single pair cannot substitute for this decision.

This executable example checks schema-1 sample integrity and computes the
numerical verdict. Run it with `python3 - REPORT.json` and the block on stdin.
It assumes the participant, workload and artifact checks above have been made.
It cannot certify which code executed. Reject malformed or missing fields.

```python
from decimal import Decimal
import json
from statistics import median
import sys


def require(condition):
    if not condition:
        raise ValueError("invalid Shovey comparison")


with open(sys.argv[1], encoding="utf-8") as source:
    report = json.load(source, parse_float=Decimal)
require(report["schema"] == 1 and report["application"]["id"] == "shovey")
require(report["platform"]["id"] == "linux")
validation = report["validation"]
require(all(validation[k] is True for k in ("passed", "referenceAvailable", "comparisonComputed")))
checks = validation["checks"]
require(checks["runs_passed"] == checks["runs_total"] == 14)
require(checks["deterministic_across_runs"] is True)
scenario, = [s for s in report["scenarios"] if s["id"] == "classic-level-1"]
metric, = [m for m in report["metrics"] if m["id"] == "process_ms"]
require(metric["unit"] == "ms" and metric["lowerIsBetter"] is True)
times = {}
for side in ("zx", "love"):
    runs = scenario["runs"][side]
    require(len(runs) == len(metric[side]) == 7)
    samples = []
    for i, run in enumerate(runs, 1):
        first = (side == "zx") == (i % 2 == 1)
        require(run["run"] == i and run["position"] == (1 if first else 2))
        require(run["exit_code"] == 0 and run["timed_out"] is False)
        require(run["validation"]["passed"] is True and run["game"] == checks["end_state"])
        require(run["validation"]["checks"] and all(c["ok"] is True for c in run["validation"]["checks"]))
        elapsed = Decimal(run["seconds"]) * 1000
        require(elapsed.is_finite() and elapsed > 0 and elapsed == metric[side][i - 1])
        samples.append(elapsed)
    times[side] = median(samples)
print(times["love"] / times["zx"], "met" if 2 * times["zx"] <= times["love"] else "missed")
```

The public report must distinguish correctness from speed. Show participant
versions, exact tier, medians, ratio and verdict on the Shovey comparison.
Preserve raw samples, pair order, source and module revisions, dirty paths,
artifact digests, compiler options, host and provider information. Report
variability, startup, CPU, p95 frame intervals, allocation and peak RSS,
payload size and build cost beside the score. Flag regressions individually.
If noise changes the conclusion, disclose it and repeat complete batches.
Never select a favorable subset. A failed validation cannot replace the last
valid published result. Show its measurement date so an older report cannot be
mistaken for a new result.

### Repeatability on Linux

Each batch ran Shovey 0.6.179 with local Ziran changes. All 126 runs passed
the same game and save checks. Each row links to all seven pairs. Times are
medians in milliseconds, with move writes summed within each run.

| ZX03 AOT batch | Ziran | LÖVE | Ziran writes | LÖVE writes | Launch to exit | Excluding move writes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [First](https://git.waozi.xyz/ziran/ziran/src/commit/5fe0d6bd3efb9a7521cea87dc34fced66156428c/site/assets/shovey-zx03-aot-linux.json) | 1430 | 3096 | 12 | 1331 | 2.165× | 1.215× |
| [Second](https://git.waozi.xyz/ziran/ziran/src/commit/81549fd14496ce33ec98bb4287970a8f3f90e5ed/site/assets/shovey-zx03-aot-linux.json) | 1364 | 2011 | 11 | 429 | 1.474× | 1.171× |
| [Third](https://git.waozi.xyz/ziran/ziran/src/commit/745f0e67512b9c056e3e417c8f481d4ebe16963a/site/assets/shovey-zx03-aot-linux.json) | 1355 | 2158 | 11 | 492 | 1.592× | 1.230× |
| [Fourth](https://git.waozi.xyz/ziran/ziran/src/commit/4915c3559fc345e5d708bab1aa60ae2ef45b0533/site/assets/shovey-zx03-aot-linux.json) | 1337 | 2071 | 12 | 459 | 1.548× | 1.202× |
| [Fifth](https://git.waozi.xyz/ziran/ziran/src/commit/17483c083127cdc1c17c8f873b184fda5f397aae/site/assets/shovey-zx03-aot-linux.json) | 1334 | 2045 | 11 | 450 | 1.533× | 1.207× |
| [Sixth](../../site/assets/shovey-zx03-aot-linux.json) | 1463 | 2646 | 15 | 646 | 1.808× | 1.392× |
| [Default ZX03](https://git.waozi.xyz/ziran/ziran/src/commit/5ac50cec5e53bebca982a3e6a3f26a71cf88d8ea/site/assets/shovey-benchmarks-linux.json) | 1482 | 2436 | 19 | 575 | 1.643× | 1.269× |
| [In-place frames](https://git.waozi.xyz/ziran/ziran/src/commit/e5ed9491eb8f16371b27b2ae9bfddc61428edfb8/site/assets/shovey-benchmarks-linux.json) | 1437 | 2479 | 15 | 577 | 1.725× | 1.326× |
| [Mixed tables](https://git.waozi.xyz/ziran/ziran/src/commit/291360e03501d70fb952538564843a6e2bf743c2/site/assets/shovey-benchmarks-linux.json) | 1437 | 2663 | 16 | 679 | 1.854× | 1.429× |

Only the first batch reached 2×. The latest Ziran median of 1,436.506 ms
exceeded the 1,331.549 ms target by about 105 ms. Ziran gained less than
1 ms over the previous batch. LÖVE took 184 ms longer, accounting for most
of the change in the ratio. All 1,517,959 profiled ZX calls used compiled
code with ordinary AOT and no training. Checkpoint encoding took 104 ms in
Ziran and 32 ms in LÖVE, including 61 ms and 7 ms respectively to reload
the board. First draw completed at 525 ms in Ziran and 700 ms in LÖVE.
Differences between these batches include changes to the shared checkout
and host timing. They do not isolate the effect of a single optimization.

### Classic 1 with one checkpoint encode per move

[Shovey 0d300c4](https://git.waozi.xyz/waozi/shovey/commit/0d300c4a579ac316a2d862ed6665c56f0c538e04)
retains the 0.6.179 version string. Both players now reuse checkpoint bytes
across saves. Keep this comparison separate from the 103-encode series above.
Require exactly one encode and a timed write on each of the same 51 moves,
with the same keys, frame numbers, final state and save digest. All other
participant, timing and validation requirements still apply.

In the [first paired comparison](https://git.waozi.xyz/ziran/ziran/src/commit/60ac31e942fdb7ff76520b6aa106f36dfe8ac75e/site/assets/shovey-benchmarks-linux.json),
all 14 runs matched. ZX03 AOT with local changes took 1,382.003 ms against
2,753.968 ms for LÖVE 11.5 with LuaJIT, a ratio of 1.993×. Subtracting each
run’s move writes before taking the medians gave a diagnostic ratio of 1.509×.

In the [repeat comparison](../../site/assets/shovey-benchmarks-linux.json),
Ziran finished first in all seven pairs. All 14 runs produced the same save
digest and final state. The median times were 1,353.537 ms and 3,502.005 ms,
respectively, for **2.587×** including all writes. The ZX03 AOT build included
local changes. Its replay recorded 566,971 compiled calls and zero interpreted
calls. Both engines slowed sharply in the final two pairs. Median total move
writes rose to 67.901 ms for Ziran and 1,521.142 ms for LÖVE. Excluding those
writes within each run yielded 1.580×. The difference in storage time makes
the headline ratio sensitive to host load. Checkpoint encoding still took
57 µs per move in Ziran and 10 µs in LÖVE. Neither player reloaded the board.

## Implementation sequence and exit criteria

Each row is open. Use one small cross-language program throughout the first
three stages. A Lua or TS caller invokes an exported C99 numeric loop, mutates
shared state through a callback and observes the result after reopening the
image. Keep an independently runnable reference for every optimization.

| Stage | Work and ownership | Evidence before advancing |
| --- | --- | --- |
| 0. Establish cost | Instrument the player, runtime, `src/compiler/` and `src/zx2c/`. Record tier per function and separate startup, solve, result and shutdown | Reproduce the application harness, show exactly which functions ran as compiled code and profile the largest exclusive intervals. Identify provider-only module logic |
| 1. Portable contract | Define the [schema](image.md), compiler writer, verifier, inspector and reference executor under `src/zx/` and `src/compiler/` | Decode and re-encode the reference vectors, reject corrupt images before effects and reopen the cross-language example in a fresh process without sources |
| 2. Typed AOT | Build the shared SSA passes, typed call ABI and x86-64 AOT route through the existing native driver | Inspect final machine code. A proven numeric loop has a direct add and backedge with no per-element generic arithmetic dispatch, allocation or tag test. Verify exact output and attach compile cost and code size |
| 3. Real player | Cover all supported frontend operations, module entry adapters, provider checks and production packaging. Add guarded lookups, call specialization, inlining and allocation elimination | Run identical images under reference and packaged AOT. Force changed types, overwritten callees, table mutations and callbacks. Compare full Shovey again. Report residual time and the next bottleneck even on a miss |
| 4. Runtime and targets | Add precise maps, generational collection, target ABI lowering, AArch64 and browser Wasm code generation | Force GC at safepoints, compare host reentry and resumption across targets. Reopen one image on native and web. Verify headless use, Android packaging and the existing desktop targets before claiming support |
| 5. Adaptive execution | Reuse AOT analysis for profile-guided builds, guarded specialization, optional JIT, on-stack replacement and deoptimization | Force guard exits before and after effects, invalidate live code, bound cache growth and account for compilation time. Demonstrate AOT on a host without JIT permission |
| 6. Measured tuning and cutover | Address remaining measured costs across startup, execution, rendering and storage. Retain SIMD or assembly only where justified | Repeat conformance, package and performance verdicts on the actual default artifact. Record unresolved targets. Close the Shovey goal only under the decision procedure above |

### Required inspection and reporting

Extend the existing `ziran inspect` and native build reports. These are proposed
fields for implementation. Keep the existing CLI truthful until supported.

- Image inspection gives format, digest, signatures, typed block parameters, operands, control-flow edges, exports, bodies, host imports, dependencies, source locations and validation errors. A module report maps each public export to its ZX body or named external capability.
- Optimization inspection gives before/after IR, proof or guard, inlined callees, eliminated checks and allocations, remaining dynamic operations, target ISA, machine-code ranges, safepoints and deoptimization sites. Record a reason for every function excluded from a requested compiled tier.
- Execution reports give the actual backend, image and code digests, per-tier function calls and sampled time, cold compilation and cache costs, guard failures by reason, inline-cache state, allocations, GC pauses and provider crossings. Keep detailed profiling separate from the timed comparison and measure its overhead. Map samples back to stable image/function/block/instruction IDs.
- Publication tooling must compute the verdict from validated samples and refuse mismatched artifacts. A human-readable label such as `native` is insufficient evidence of compiled application code. Preserve separate application and core-module results in the report schema and UI.

### Conformance matrix

Run the relevant [existing suites](../../tests/coverage/README.md), including
[behavior](../../tests/coverage/behavior/README.md) and
[conformance](../../tests/coverage/conformance/README.md), first on the current
baseline and then on each supported ZX03 mode. Record unsupported combinations
as untested. Compare reopened images with the in-memory path. Use independent
language references where available to detect shared frontend mistakes.

| Area | Required boundary cases and comparison |
| --- | --- |
| Loader and linking | Truncated records, overflowing counts, invalid types or dominance, bad edge arity, ABI mismatch, cycles, duplicate initialization, missing capability, stale AOT and profile mismatch. No side effects on rejected input |
| Numeric and memory | Width boundaries, shifts, overflow, NaN, signed zero, subnormals, unaligned access, aliasing, struct copies, pointer lifetime and errors. Compare raw bytes where visible |
| Dynamic semantics | Lua nil holes, metatables, binary keys, multiple returns, closures, JS getters, proxies, holes, prototypes and mutated callees. Compare effects in order, including exceptions |
| Tier transitions | Force every recorded guard to fail, interrupt loops, reenter from providers, suspend and resume, throw during conversion and materialize shared virtual objects. Compare call counts and exact continuation state |
| Lifetime | Force minor and major collection during callbacks, handle retention, finalization and code retirement. Compare reachable identities, resource release and peak live data |
| Modules and hosts | Use the same C99 export from every supported frontend. Compare native and browser values, effects, released wire bytes, saved identities, errors and provider calls. Verify rendering and event parity separately from timing |

### Migration and completion

Keep ZX02 explicitly versioned while ZX03 is under development. Select the
reader by exact header. A ZX03 request must fail if the producer, target or
provider lacks support. Never relabel ZX02 bytes, infer lost types as facts,
substitute another runtime or convert installed applications implicitly.
Rebuild from original source and locks. Keep existing released file formats,
protocol identifiers, save data and module identities intact. Treat a binary-only
ZX02 dependency as an explicit migration dependency.

Before changing the default, inventory the CLI, embedder, desktop and mobile
players, browser loader, package builder, updates, module registry and cached
artifacts. Require an explicit compatibility result for each supported consumer.
Ship matching loader and image versions together. Reverting a release selects a
known matching package as an explicit deployment action. A failed load must
never cause automatic execution of an older package.

For every milestone report the changed layer, exact revision and artifact,
actual tier, local tests, uncovered cases, measurements and remaining work.
Keep the performance goal open on a miss. An implementation decision that
changes this contract must update the design and its acceptance criteria in
the same review, with the reason and evidence for the change.
