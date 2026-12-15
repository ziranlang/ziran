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

Profile startup, asset loading, draw submission, rendering, result frames
and shutdown alongside game logic. Compute each derived quantity within a
run before taking its median. Sum move costs within that run. Encoding can
include reload and CPU spans threads. Adding nested timers double-counts
work. Always rebuild both participants for the same comparison.

## Linux Shovey performance contract

Use the [application harness](../../tests/benchmarks/applications/shovey/README.md)
and the [application comparison](https://ziran-lang.org/benchmarks?platform=linux&kind=applications&compare=shovey).
The following command runs seven pairs for each scenario and writes a
candidate report outside the site. Keep the same scratch
filesystem between comparisons.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 TMPDIR=/mnt/storage/Projects/tmp \
  tests/benchmarks/applications/run --app shovey --platform linux --runs 7 \
  --zx03-aot --cpu-profile --campaign --output /tmp/shovey-candidate.json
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
production configuration. A suite average, a solve time, a CPU ratio
or the best single pair cannot substitute for this decision.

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

In the [repeat comparison](https://git.waozi.xyz/ziran/ziran/src/commit/0f5c50b60c9418573de1d2dbb4384ee2bf2848e3/site/assets/shovey-benchmarks-linux.json),
Ziran finished first in all seven pairs. All 14 runs produced the same save
digest and final state. The median times were 1,353.537 ms and 3,502.005 ms,
respectively, for **2.587×** including all writes. The ZX03 AOT build included
local changes. Its replay recorded 566,971 compiled calls and zero interpreted
calls. Both engines slowed sharply in the final two pairs. Median total move
writes rose to 67.901 ms for Ziran and 1,521.142 ms for LÖVE. Excluding those
writes within each run yielded 1.580×. The difference in storage time makes
the headline ratio sensitive to host load. Checkpoint encoding still took
57 µs per move in Ziran and 10 µs in LÖVE. Neither player reloaded the board.

### Shovey 0.6.180 on Linux, 15 December 2026

The [previous report](https://git.waozi.xyz/ziran/ziran/src/commit/ef7373bba4d7ad2b18e2483995571564a45b12c5/site/assets/shovey-benchmarks-linux.json) compares
[Shovey 4ffa423](https://git.waozi.xyz/waozi/shovey/commit/4ffa423c756ea957de2c7b4cb0e4eb514c356693)
under ZX03 AOT and stock LÖVE 11.5 with LuaJIT. All 14 runs matched the
51-move keys, frame numbers, one encode and one timed write per move, cell
226, 176 frames, 75 result frames and the save digest above. The compiler
was frozen before the two builds. The SDK had local edits. Both participants
used the same local services, including Entity `e2659ef` ahead of the
`a263b2d` pin. This measures the development configuration. The execution
replay recorded 540,693 compiled calls and zero interpreted calls.

Median launch to exit took **1,444.160 ms versus 2,939.448 ms**, or **2.035×**.
Ziran won all seven pairs and reached 2× in five. Its median cleared the
threshold by 25.564 ms. Total move writes per run had medians of 15.836 ms
and 737.096 ms. Subtracting writes inside each run gives 1,427.464 ms and
2,210.951 ms, or 1.549×. Storage timing still materially affects the result.

First draw took 571.491 ms versus 722.324 ms. Loading took 192.137 ms versus
177.728 ms. Investigate campaign loading (53.952 ms versus 19.481 ms) and
atlas JSON (35.591 ms versus 6.967 ms) before optimizing save encoding
(3.543 ms versus 0.858 ms across all moves). These timers overlap with
other phases. The payload was also larger at 47,502,452 versus 28,467,910 bytes.

### Rendered game and campaign replay, 15 December 2026

The [first campaign report](https://git.waozi.xyz/ziran/ziran/src/commit/0980827ce7e8d1443ba41fc5863c8b8ee689c1cd/site/assets/shovey-benchmarks-linux.json) uses
[Shovey 4155a7b](https://git.waozi.xyz/waozi/shovey/commit/4155a7b085c8c224f45c8682aa70172ca3082c68)
with the same version number, a newer game revision, the local SDK and
Entity `e2659ef`. The frozen compiler produced both ZX03 AOT images. The
rendered replay recorded 540,180 compiled root calls and zero interpreted
calls. All seven pairs matched moves, frames and checkpoint bytes.

Ziran won every rendered pair and reached 2× in three. The medians were
**1,107.570 ms versus 2,118.196 ms**, or **1.912×**. Ziran missed the 2×
target by 48.472 ms. Median total writes were 9.386 ms and 487.417 ms.
Subtracting writes per run gives 1,097.463 ms and 1,630.779 ms, or 1.486×.
Both players ran faster than in the preceding batch. Changes to the game,
host load and storage times prevent assigning that change to the compiler.
First draw took 461.782 ms versus 637.362 ms. Campaign loading (38.760 ms
versus 16.894 ms) and atlas JSON (29.617 ms versus 7.312 ms) still favor
LuaJIT. Median update and draw also favor LuaJIT, while their p95s favor ZX.

The campaign series reused those exact packages for seven additional pairs.
Every process won 176 levels over 25,792 actions with matching final states.
This mode exits before the normal rendering and save loop. Its medians were
**1,415.308 ms versus 396.071 ms**, a **3.573×** advantage for LÖVE. Three
separate diagnostic replays sampled the launch thread 1,020 times. Of those,
211 landed in `ShoveyShootersStep` and 163 in `ShoveyShadowAdvance`. Both
scan board arrays. The instrumented entry recorded 2,139,110 compiled root
calls, zero interpreted calls and 17 collections per replay. Profile these
loops separately from startup, drawing and persistent writes.

### Board scans, 15 December 2026

The [array scan report](https://git.waozi.xyz/ziran/ziran/raw/commit/df03ddd66694d8e1e560cc607808e97b133aae67/site/assets/shovey-benchmarks-linux.json) uses the
same Shovey revision, assets and providers. The SDK included local changes.
One frozen compiler built both entries with the [guarded array scan](https://git.waozi.xyz/ziran/ziran/commit/a9080ca647c7acce2119dee10a17fb0da5c5777d).
All 14 rendered runs matched the frame sequence, moves and checkpoint digest.
The separate execution profile counted 540,180 compiled calls and zero
interpreted calls.

**The rendered game met the 2× target** at **955.176 ms versus 1,953.080 ms**
(2.045×). ZX03 won seven pairs and reached 2× in four. Its median was
21.364 ms below half the LÖVE median. Median time spent writing saves was
8.599 ms versus 432.107 ms. After subtracting writes per run, the medians
were 946.577 ms versus 1,500.524 ms (1.585×). An additional untimed pair
recorded 6 disk synchronizations of `local.campaign` in Ziran and 58 in
stock LÖVE. Identical final bytes do not imply equivalent durability between
writes. Both players improved since the previous batch. Host load and disk
latency limit what the full-game ratio tells us about code generation.

The 176-level replay matched all 25,792 actions and final states in seven
more pairs. **LÖVE won by 3.096×** at 369.660 ms versus 1,144.336 ms for
ZX03. Three separate ZX03 replays yielded 842 launch-thread CPU samples.
`ShoveyShadowAdvance` accounted for 21, down from 163 of 1,020.
`ShoveyShootersStep` remains the largest sampled game function with 220.
The replay skips normal rendering and save writes. It measures loading,
game rules and serialization separately from the rendered target.

### Reusing boolean results in read-only scans, 15 December 2026

The [predicate change](https://git.waozi.xyz/ziran/ziran/commit/6efa7b0099fdf9be8283e94ef02d246d5d9af314)
checks captured values once per batch. On the same ZX03 input, 25,000 calls
to the shooter loop over 240 nonmatching cells took 478.43 ms before and
43.55 ms after (medians of 11 alternating pairs). Both outputs matched
LuaJIT. This isolates the common path through a single function.

For the [controlled campaign comparison](https://ziran-lang.org/benchmarks?platform=linux&kind=applications&compare=shovey#game-history),
run the 176 stored solutions in each production library, alternating order
and giving each process a fresh home. Use one production image (`93642e98c242`),
runner (`850ad08545b3`), provider set and asset bundle for all 14 runs.
Only `program.so` changed, from `26b804078cce` to `c935a7baef78` (SHA-256
prefixes). Every result matched the same 176 output lines. The newer library
won every pair. Median elapsed time fell from 1,230.292 ms to 889.515 ms
(27.7%) and median process CPU time from 1,242.321 ms to 904.044 ms (27.2%).
The comparison isolates the two compiled libraries and excludes normal
rendering and progress writes. Only the separate LÖVE pairs determine the
2× verdict.

The [19:30 UTC report](https://git.waozi.xyz/ziran/ziran/raw/commit/f93728fb25aa22313b810c073dd6b2b3646522cf/site/assets/shovey-benchmarks-linux.json)
uses the same game revision and a frozen compiler with local SDK changes.
**ZX03 met the rendered target** at **1,312.301 ms versus 2,788.445 ms**
(2.125×). It won all seven pairs and reached 2× in five. Every run matched
51 moves, 176 frames and the final checkpoint. The diagnostic counted
540,180 compiled calls and zero interpreted calls. Both players took longer
than in the previous batch. The ratio alone cannot establish a compiler gain.

Median move writes totaled 13.699 ms versus 701.950 ms. Subtracting writes
within each run gives 1,298.602 ms versus 2,088.178 ms (1.608×). A separate
pair again recorded 6 versus 58 synchronizations of `local.campaign`.

All 14 campaign runs matched 176 final boards over 25,792 actions each.
**LÖVE won the campaign by 2.100×** at 460.264 ms versus 966.727 ms for
ZX03. In three separate diagnostics the shooter loop accounted for 69 of
641 launch-thread samples, down from 220 of 842. The shadow scan accounted
for 32. Campaign loading (44.524 ms versus 19.160 ms) and atlas JSON
(30.130 ms versus 7.276 ms) also favor LÖVE in the rendered game.

### Where the campaign loses time, 15 December 2026

The [seven diagnostic pairs](https://ziran-lang.org/benchmarks?platform=linux&kind=applications&compare=shovey#game-history)
used the same temporary instrumentation in both copies of `replay.verifyCampaign`.
Read `love.timer.getTime` before choosing the level, before the action loop,
after the loop, after `engine.ShoveySave` and after printing. Sum each interval
over 176 levels per process. Subtract their sum from process wall time to find
time outside the measured intervals. Use fresh homes, alternating order and the
same final board checks as the regular campaign. The timed source, AOT library
and LÖVE archive had SHA-256 prefixes `fe27ecf8b7b0`, `9f740f843cf9` and
`4231cad85003`. All 14 outputs matched the regular campaign.

The largest median difference was the 25,792-action loop at 447.450 ms versus
57.654 ms. Setup took 115.610 ms versus 18.119 ms. Encoding took 125.089 ms
versus 15.482 ms. Shovey loads the original board inside the first save of each
level. Across the campaign the regular ZX03 profile counted 352 calls to
`ShoveyLoadData` and 253,440 calls to `ShoveyByte`. This measures the entire
encoding operation, including the second load. It does not isolate the cost
of the second load alone.

Resolving all local text symbols by address and size in the regular campaign's
`program.so` found 64 of the 641 samples in `zx_lua_fetch`, 32 in
`zx_lua_invoke` and 27 in `zx_guard_number`, in addition to the 101 samples
in the two scan functions. These are exclusive sample counts. Timer overruns
and inlining limit attribution. Prioritize direct typed scan loops, guarded
field slots and inlining small pure rule functions. Verify invalidation on
mutation and compare all board digests before accepting a speedup.

### Byte classifiers and loop arithmetic, 15 December 2026

In the [20:29 UTC batch](https://git.waozi.xyz/ziran/ziran/raw/commit/ba5be68bf1b172f06f333cd192fb3eb77883deb3/site/assets/shovey-benchmarks-linux.json),
[Shovey e438813](https://git.waozi.xyz/waozi/shovey/commit/e438813b43bbbfa3734052459ae8bddc54e34a9b)
used a frozen compiler (`33092860c356`) with local SDK changes. The Android
packaging function changed during the build. The Linux packaging code,
game sources and assets matched the recorded inputs. Both ZX03 packages
used the same runner and providers. Production compilation took 200.1 s and
packaging the instrumented image took 187.548 s, outside the measured runs.

The rendered game met the 2× target. ZX03 took **1,308.977 ms** versus
**2,674.226 ms** for LÖVE (2.043×). It won all seven pairs, four by at least
2×. All 14 runs matched the keys, 51 moves, 176 frames and checkpoint digest.
The execution profile counted 514,469 compiled calls and zero interpreted
calls. Median move writes totaled 15.252 ms versus 689.097 ms. Subtracting
writes per run yielded 1,293.725 ms versus 1,917.262 ms (1.482×). A separate
pair recorded 6 versus 58 synchronizations of the checkpoint. This result
depends on storage latency and each player’s normal synchronization policy.

In the campaign LÖVE still won by **1.603×**, with 464.028 ms versus
743.647 ms. All 14 runs matched every board. The game artwork and host load
changed between batches. To isolate the ZX03 changes, both versions ran one
image (`3fea311adcc4`) containing the same rules, boards and solution strings.
This omitted JSON loading, graphics and persistent saves. Both matched LuaJIT
on all 176 boards. The new package won all nine alternating pairs, reducing
median elapsed time from 681.930 ms to 416.558 ms (38.9%). See the
[paired samples](https://ziran-lang.org/benchmarks?platform=linux&kind=applications&compare=shovey#game-history).

In the [separate phase diagnostic](https://git.waozi.xyz/ziran/ziran/raw/commit/ba5be68bf1b172f06f333cd192fb3eb77883deb3/site/assets/shovey-phases-linux.json),
setup took 81.183 ms versus 18.064 ms, actions 258.703 ms versus 59.446 ms and
encoding 92.426 ms versus 14.441 ms. Each campaign profile counted 1,807,498
compiled calls and zero interpreted calls. Three profiles yielded 461 CPU
samples, with 1,380 timer overruns. Of those samples 29 fell in `zx_lua_fetch`,
28 in `ShoveyLoadData`, 20 in `ShoveyShootersStep`, 14 in `ShoveyShadowAdvance`
and 11 in `zx_lua_invoke`. Use these counts to prioritize field lookup and
board traversal. The overruns and inlining limit time attribution.

### Consecutive array reads, 15 December 2026

The [20:47 UTC batch](https://git.waozi.xyz/ziran/ziran/raw/commit/a6182f820e5db23897404217f5e9cc352ecab51a/site/assets/shovey-benchmarks-linux.json) **missed**
the 2× target. ZX03 won all seven pairs and reached 2× in three. Medians were
**1,179.929 ms** and **2,195.989 ms** (1.861×), leaving 81.935 ms to remove at
this LÖVE median. All 14 runs matched the game state and checkpoint. The frozen
compiler (`97aaeaa54182`) included local SDK edits. F-Droid packaging and an
Android build function changed during measurement. The Linux packaging code,
game sources and assets matched. Production and instrumented builds took
167.8 s and 170.577 s. The rendered profile recorded 514,469 compiled calls
and zero interpreted calls.

Move writes took 10.449 ms and 463.293 ms. A separate run recorded 6 and 58
checkpoint synchronizations. Subtracting writes within each run gave 1,169.832 ms
and 1,737.888 ms (1.486×), close to the previous 1.482×. LÖVE's lower write
latency accounts for much of the change in the overall ratio. Compare the
[15 alternating pairs](https://ziran-lang.org/benchmarks?platform=linux&kind=applications&compare=shovey#game-history)
for the effect of checking a dense array span once. With the same rules image,
runner and provider, changing only generated code reduced median time from
418.473 to 381.801 ms (8.8%, 12 wins). All boards matched LuaJIT.

The campaign still favored LÖVE by 1.525× (628.023 vs 411.944 ms). In the
[phase diagnostic](https://git.waozi.xyz/ziran/ziran/raw/commit/a6182f820e5db23897404217f5e9cc352ecab51a/site/assets/shovey-phases-linux.json), playing the
solutions accounted for the largest gap (217.586 vs 53.798 ms), followed by
encoding (91.219 vs 14.914 ms) and setup (79.964 vs 18.215 ms). All 176 boards
matched in both tests. Each of three campaign profiles showed 1,807,498 compiled
calls and zero interpreted calls. Of 453 CPU samples, 37 fell in `ShoveyLoadData`,
34 in `zx_lua_fetch` and 19 in `zx_builder_get`. There were 1,352 timer overruns.
Treat these as leads for reducing repeated field lookup and board decoding.

The [rendered timeline](https://ziran-lang.org/benchmarks?platform=linux&kind=applications&compare=shovey#game-timeline)
separates the first draw (453.625 vs 656.514 ms), the winning frame (74.987 vs
49.918 ms) and the next 120 intervals (281.285 vs 551.688 ms). For the winning
move, key handling took 73.329 vs 44.589 ms and included 0.532 vs 24.411 ms
in file writes. Profile completion processing separately from encoding. Three
extra ZX03 software GL runs spent a median 220.52 ms in buffer swaps over 176
frames, including 104.86 ms across the 45 intervals immediately after the win.
These calls can wait for earlier drawing. Do not add them to frame time.

A temporary counter in `zx_lua_byte_field` saw 10,243,962 lookups and
18,028,099 bucket probes in one isolated rules replay. Two experiments with
the same generated C and runner lost to the current implementation. Median
time across 12 runs was 376.846 ms unchanged, 395.781 ms with a thread-local
bucket hint and 425.269 ms with only a first-bucket identity check before
calling `zx_table_get`. A separate 12-run comparison found little change with
`-O2` (374.386 vs 374.229 ms at `-O1`). None of these changes shipped. Focus on
eliminating repeated reads across proven effect-free regions.

### Separate redraw regions, 15 December 2026

The [21:37 UTC batch](../../site/assets/shovey-benchmarks-linux.json) **met**
the 2× target at **1,430.581 ms** for ZX03 AOT and **2,956.929 ms** for stock
LÖVE 11.5 with LuaJIT (2.067×). ZX03 won all seven pairs, four by at least 2×.
All 14 runs matched on 51 moves, 176 frames, 75 result frames, final state and
checkpoint bytes. The two players shared 76 game Lua files and 425 assets.
All 176 Ziran frames also matched the previous renderer pixel for pixel.

Both players took longer than at 20:47. ZX03 CPU time rose from 1,127.051 to
1,169.202 ms and its p95 frame interval from 7.519 to 9.901 ms. LÖVE spent
768.299 ms writing saves versus 15.648 ms for ZX03. Removing move writes within
each run gave 1,404.528 vs 2,209.054 ms (1.573×). The higher overall ratio
does not establish a repeatable 2× advantage. The first draw took 543.562 vs
735.963 ms and the 120 intervals after winning took 352.009 vs 718.207 ms.
The winning frame went the other way at 89.554 vs 56.719 ms.

Five separate runs per engine on the 20:47 build spent roughly 30 ms each
synchronizing files on the winning frame. Key handling took 87 vs 36 ms.
In three additional ZX03 runs, converting the 22.05 kHz victory sound to
48 kHz took a median 31 ms. A mono conversion lost one output frame, so the
original conversion remains in use. The timers overlap.

The [renderer change](https://git.waozi.xyz/ziran/love/commit/f45e2e462e537df7d313a5d419ec2d5a65f396d5)
keeps two distant changes separate on preserved software surfaces. On the same
wrapped image, replacing just the LÖVE provider reduced draw calls from 2,809
to 2,203 and vertices from 188,571 to 161,487. All 176 frame hashes matched,
as did 53 frames in a separate test covering alpha blending, clipping, texture
changes and explicit flushes. Nine alternating pairs gave launch-to-exit medians
of 1,571.38 vs 1,553.67 ms. Variation was larger than the observed change.

The rendered profile recorded 514,471 compiled calls across 735 bodies. Of
these, 427 were game and entry functions, 280 were packaged module functions
and 28 belonged to the benchmark. No calls were interpreted. These counters
cover root runtime closures. Native graphics, audio and other host work remain
separate. Three additional campaign profiles each recorded 1,807,500 compiled
calls and none interpreted. Of 467 CPU samples, 28 landed in `ShoveyLoadData`,
16 in `ShoveyShootersStep` and 14 in `ShoveyTerrain`. There were 1,394 timer
overruns. The counts identify profiling leads but cannot establish elapsed shares.

The unrendered campaign favored LuaJIT (669.106 vs 459.500 ms). The
[phase replay](../../site/assets/shovey-phases-linux.json) isolated the largest
gap in the 25,792 actions (223.551 vs 54.312 ms). Setup took 87.724 vs 19.377 ms
and encoding took 94.763 vs 14.973 ms. Both tests produced identical final
boards for all 176 levels. Next, reduce repeated tile classification in the
move loop and avoid decoding the original board again when encoding a save.
Check every board and save digest after each change.

The production build took 206.2 s. Both images used the frozen compiler
`e6011248d46b` with local SDK changes. Compiler sources changed during the
build. Shovey moved from `3166984` to `13ed19e` during packaging. The changed
files were two scripts and two tests. The Linux player source, gameplay, assets
and lock were identical. The first bridge compile lacked the LuaJIT include
path. With the headers located, the harness resumed at the bridge before any
game ran. The instrumented packaging estimate (196 s) spans the image and
launcher file timestamps. Build times are outside the score.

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
[conformance](../../tests/coverage/conformance/README.md), on each supported
ZX03 mode. Record unsupported combinations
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

### Compatibility and completion

Accept only verified ZX03 images. Reject mismatched headers, unsupported
features and unavailable providers before initialization. Rebuild applications
and dependencies from source and locks. Preserve protocol identifiers, save
data and module identities.

Check the CLI, embedder, desktop and mobile players, browser loader, package
builder, updates, module registry and caches. Ship the matching loader and
image together. A failed load must never start another package automatically.

For every milestone report the changed layer, exact revision and artifact,
actual tier, local tests, uncovered cases, measurements and remaining work.
Keep the performance goal open on a miss. An implementation decision that
changes this contract must update the design and its acceptance criteria in
the same review, with the reason and evidence for the change.
