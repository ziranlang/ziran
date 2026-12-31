# Shovey on Linux with Ziran and stock LÖVE

Run from the Ziran repository with its current Shovey checkout and locked
modules installed. The Linux host needs the Shovey player build dependencies,
stock LÖVE 11.5 with LuaJIT, LuaJIT development headers (`libluajit-5.1-dev`
on Debian), Xvfb, Mesa software GL, `findmnt`, `make` and `pkg-config`.
`LUAJIT_CFLAGS` can point to the installed LuaJIT headers.

The harness checks those headers with the actual C compiler before building
either player. For headers in a nonstandard prefix, set include flags, for
example `LUAJIT_CFLAGS=-I/path/to/include/luajit-2.1`. This is only a build
prerequisite for the stock LÖVE comparison bridge. Ziran does not run the
game through LuaJIT.

## Full capture with a durable receipt

Use the repository workflow for a fresh seven-pair rendered comparison,
seven-pair campaign and separate seven-pair phase diagnostic:

```sh
python3 -B tests/benchmarks/applications/shovey/capture.py \
  /path/outside/checkout/new-evidence \
  --lock /path/to/shared-benchmark.lock \
  --memory-mib 8192 --headroom-mib 2048 --scratch-mib 4096
```

For a current SDK comparison, check the production provider selection first.
The Lua frontend now uses the native descriptor selected by the project.
The [locked 0.7.1 capture](../../suites/omega-locked-20261227/README.md)
verified that the packaged player launches without local links. An earlier
compiler emitted `love.denseTable` for an installed provider that lacked it.
That failed launch supplied no timings. The [earlier SDK comparison](../../suites/omega-20261227/shovey.md)
explicitly used development
links for `ziran/love`, `ziran/lua`, `ziran/zip` and `ziran/crypto` to the
corresponding SDK modules. Use the [local package link workflow](../../../../docs/packaging.md#local-module-development)
for that comparison. Preserve existing links and remove only temporary links
after verification. Report linked SDK results separately from locked builds.

The resource values are conservative allowances supplied by the caller,
not measured build peaks. Review previous receipts and current workload size
before choosing them. Admission occurs after acquiring the shared lock and
fails plainly when RAM or scratch is insufficient. Builds use `MAKEFLAGS=-j1`.
The receipt records the largest reaped child process RSS separately; this is
not a sum of concurrent processes.

`capture.json` records waiting, scoring, phases, complete or failed, including
the source HEAD, admission, retained scratch path and report hashes. An existing
receipt prevents accidental duplicate invocation. Read the receipt and managed
command result before launching another capture. A failure preserves evidence
and never publishes a partial report. This command does not commit or deploy.

After building and again before campaign replay, the harness checks the
original source hashes outside timed pairs. A changed or missing file stops
the next stage. Full snapshots still detect added files and tool changes.

Before/after manifests freeze source bytes, installed locked packages, LuaJIT
headers, compiler/runner and host tools. Each snapshot checks the installed
host source files under the project cache against `ziran.lock` and records
their hashes, so edits or removals during a capture invalidate the result.
The source manifest reads the compiler, runtime and runner repositories
directly, including new untracked sources. A rejected capture identifies the
first changed paths. The source-byte check allows unrelated documentation
commits and records HEADs separately. The separate
phase report is tied to the exact scored report SHA-256. Temporary builds,
saves and raw traces remain outside Git. The instrumented build reuses the
canonical game's exact installed lock cache, without updating package versions.

Recheck the reports and retained scored artifacts without running new timings:

```sh
python3 -B tests/benchmarks/applications/shovey/verify.py \
  /path/to/shovey-benchmarks-linux.json /path/to/shovey-phases-linux.json \
  --scratch /path/to/retained/shovey-benchmarks-build
```

Verification covers all 26 metrics, alternating pairs, checkpoints, active
stock LuaJIT, compiled ZX01 execution, all 176 final boards, phase totals and
the retained binary/source hashes. The raw scored and phase JSON remain
unchanged. Compare timings within one paired batch; comparisons between game
versions or SDK revisions cannot isolate an individual optimization.

Check the browser's charts, phase table and exact downloaded bytes on private
headless Chromium at desktop and phone widths:

```sh
node tests/benchmarks/applications/shovey/test_site.mjs /path/to/new-evidence
```

The default check serves the two verified JSON files on localhost. Set
`SHOVEY_CANONICAL_ASSETS=1` to test the repository’s site files on localhost.
Both modes leave the site unchanged and record `published: false`.

After deployment, run the same check with `SHOVEY_LIVE=1`. Chromium opens
[the public comparison](https://ziran.run/benchmarks?platform=linux&kind=applications&compare=shovey)
and verifies both downloads against the supplied evidence. Only a successful
live check records `published: true`. The three modes write `browser-staged.json`,
`browser-canonical.json` or `browser-live.json` beside the capture, with the
checked URL and timestamp. Use a fresh evidence directory for each check.

```sh
TMPDIR=/mnt/storage/Projects/tmp \
  tests/benchmarks/applications/run --app shovey --platform linux
```

The public report at `website/site/assets/shovey-benchmarks-linux.json` requires
seven pairs and automatically includes the CPU profile and campaign replay.
Use `--output FILE` for a separate report. That allows `--runs N` (default
seven) and makes `--cpu-profile` and `--campaign` opt-in. `--keep`
retains the scratch tree under TMPDIR. Use the same filesystem for all runs
when comparing reports. It holds both participants' isolated save folders.

For the [Shovey performance target](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/acceptance.md), use
seven alternating pairs. The production Ziran player's median launch-to-exit
time must be at most half the stock LÖVE median in that same comparison.
`validation.passed` records workload correctness. Evaluate speed separately.

The default Linux player uses ZX01 ahead-of-time compilation. The explicit
`--zx01-aot` option selects the same configuration. To measure the reference
interpreter separately, use `--zx01 --output /tmp/shovey-interpreter.json`.

The production benchmark builds a
ZX01 archive under the scratch directory. Both entries use one compiler
binary, the same packaged runner, providers and assets. The wrapper changes
function IDs and the image digest, so each image gets its own `program.so`.
The harness records both code digests and rejects an interpreted or mixed
execution profile.

Add `--cpu-profile` to `--zx01-aot` on Linux glibc x86-64 or AArch64 with
`nm` installed. Only the separate diagnostic replay requests samples. The
launch thread requests one sample per millisecond of CPU time from loading
through the game loop. Inspect `participants.zx.execution.cpu` for observed
sample counts, timer overruns, objects, exported symbols and linked function
IDs within `program.so`. A timer tick may be delayed or coalesced. Counts
exclude blocked time, other threads and teardown. `--keep` retains the raw
`runs/diagnostic/cpu.tsv`. For other programs set `ZIRAN_CPU_PROFILE` to an
output file when invoking `ziran-run` directly.

`--campaign` adds a separate series using the same packages and alternating
order. `SHOVEY_VERIFY_ROUTES=1` runs the game’s own 175 Classic solutions and
chest solution. Each process starts in a fresh home, loads the campaign,
plays all routes, serializes the boards and quits before normal rendering and
progress writes. Every run must win all levels with identical action counts,
changed counts, moves and serialized states. `campaign_replay` includes the
level results, per-run elapsed and CPU microseconds, peak RSS and SHA-256 of
the 176 level lines joined by LF without a trailing newline. These timings
are independent of the Classic 1 target. The main harness and campaign
runner have separate source digests so an existing batch can be extended
using its retained packages without changing its measurements.

## Where the campaign spends its time

Keep the seven-pair AOT benchmark with `--campaign --keep` and use the
printed scratch path and the same `XDG_CACHE_HOME` for the diagnostic.

```sh
python3 -B tests/benchmarks/applications/shovey/phases.py \
  /tmp/shovey-candidate.json "$SCRATCH" --output /tmp/shovey-phases.json
```

This builds a separate instrumented image and LÖVE archive. It verifies the
retained game sources, compiler, launcher, runtime, providers, bridge and
stock LÖVE against the first report. Both players time setup, actions,
encoding and printing with the same five calls to `love.timer.getTime` per
level. Encoding includes the original board read. Other time is process
elapsed time minus these four spans in each run. It includes startup,
campaign parsing, time between levels and shutdown. Each column has its
own median. Ziran runs first in odd pairs and LÖVE runs first in even pairs.
Every run must reproduce all 176 level lines from the scored packages.
The output includes the source report's SHA-256 and the individual samples.
Keep these timings separate from the launch-to-exit score.

## What runs

The harness builds the current production player with `scripts/player.py linux`.
It compiles an instrumented entry with that compiler and runs it with the
packaged ZX runner, native providers and production assets.

The other command is `love shovey.love`. Stock LÖVE runs the original game
Lua in LuaJIT, including the event loop, gameplay, graphics, audio and save
writes. The archive starts with the production asset ZIP. `stock-require.lua`
binds relative imports to their source chunks and supplies Linux filesystem
extensions. `providers.lua` imports Shovey's non-Lua dependencies in a separate
ZX image. `bridge.c` exposes those modules to LuaJIT in the same process,
using the production provider libraries and the same VM sources as the runner.
This includes Entity, localization, hashes, HTTP, the UI and Island bindings.
The bridge has no game loop. Its startup, memory and file sizes count toward
LÖVE. The benchmark covers Classic gameplay. It does not test the profile UI,
sign-in, purchases, downloads or playing the Island guest.

## Workload and verification

Each pair alternates launch order. Each process runs on private Xvfb with two
software GL threads and a fresh home and save directory. The default loops run
freely. Only the simulation step is fixed at 1/60 second so the same animations
and result screen span the same frames. Durations use real elapsed time.

The harness queues Return after 22 completed frames and a ready title. This
allows 12 frames for the 0.2-second fade and one per startup step. All frames
count toward launch time, including any earlier title frames. It opens Classic 1,
declines the update prompt, advances
the guide and queues each authored move through normal keyboard events. It
waits for the win, continues for 120 frames and verifies the result view drew.
Both sides must pass every check, exit cleanly and match on moves, key sequence,
player cell, level, outcome, frame counts and SHA-256 of `local.campaign`.
A failure stops publication and leaves the previous report intact.

## Reading the measurements

- Launch to exit is wall time for the entire process, including the result
  screen and shutdown. It excludes the build and private display setup.
- Process CPU time sums user and system time from `wait4` for all participant
  threads including software rendering. Multiple threads can run simultaneously.
- First draw runs from process launch to completion of the first `love.draw`.
  Entry evaluation includes loading the bridge in LÖVE. Game loading includes
  both the campaign and sprite atlas. Each JSON measurement is nested inside
  its corresponding load operation.
- A move frame includes dispatch, the key handler, update, draw and loop overhead.
  Checkpoint encoding includes any reload of the original board for comparison.
  An unchanged board can reuse that comparison data. A zero reload time means
  no measured time in the loader during that move.
  File writes are separate. Both are inside the key handler. Timings overlap.
- Frame intervals run from one draw completion to the next. The first frame
  has no interval. These are software-rendered timings without physical display
  pacing. The overall median includes time on the result screen.
- Peak RSS comes from `wait4`. Xvfb is a separate process. LuaJIT heap samples
  and ZX heap-slot estimates remain separate diagnostics. Footprint counts the
  instrumented game, engine, providers and assets once, excluding system libraries.

## Execution and scoring

After timing, the harness repeats the same Ziran game once with
`ZIRAN_EXECUTION_PROFILE` set to a private file. The Linux runner counts
interpreted and compiled closure entries by linked function ID on the root
runtime thread. `loaded` groups functions appended during execution. Host
provider calls are outside these counts. The report stores them under
`participants.zx.execution`, alongside the instrumented image identity in
`artifacts.zx.bench_image`. The replay must reproduce the timed game state.
`top_by_entries` resolves the ten most frequently called functions against the
exact timed image. Counts indicate frequency and do not measure time spent in a
function. Timed runs exclude profiling. The stock participant must report an active JIT.

The same replay writes `runs/diagnostic/heap.json` to `participants.zx.execution.heap`.
Set `ZIRAN_HEAP_PROFILE` to a file path for other Linux runner programs. Schema 1
counts root runtime objects from image loading to the end of execution, before
teardown. `allocated_objects` counts new heap objects, `peak_objects` counts the
maximum before reclamation, and `end_objects` includes uncollected garbage.
`accounted_bytes` sums the VM allocation budget including tracked backing store
growth. This excludes external provider memory and allocator overhead. `collections`,
`gc_ns` and `longest_gc_ns` cover tracing through sweep in monotonic wall time,
excluding execution of finalizer callbacks. Timed samples clear the profile variables.

`performance` records both launch-to-exit medians in microseconds, their ratio
and the 2× verdict. Only seven complete pairs qualify. Other counts produce a
diagnostic result. Compare the integer medians before rounding for display.

## Standalone campaign across LÖVE hosts

`campaign_targets.py` measures the Classic replay independently of the full game.
It assembles an ephemeral Lua entry from the current Shovey checkout. Both players
get the same approved boards and the same five game chunks with their relative
imports bound once. The runner uses the existing phase probes in `verifyCampaign`.
It collects the complete output lines in memory and checks their digest after the
replay. Nothing from the game is bundled in this repository.

Use the [LÖVE workload prerequisites](../../love/README.md) and a new output path
for each target. Run one at a time. Reserve the phone before using Android.

```sh
replay=tests/benchmarks/applications/shovey/campaign_targets.py
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS
export HARMONY_DESKTOP_RECOVERY=0
tools/private-display python3 -B "$replay" --platform linux --output "$out/replay-linux.json"
tools/private-display python3 -B "$replay" --platform web --output "$out/replay-web.json"
tools/private-display python3 -B "$replay" --platform wine --output "$out/replay-wine.json"
python3 -B "$replay" --platform android --serial "$ANDROID_SERIAL" --output "$out/replay-android.json"
```

Each target requires seven alternating pairs of fresh launches. Every launch must
win all 176 boards and reproduce the verified 25,792-action digest. Each phase
is the sum of elapsed times across boards. The action timer excludes startup,
parsing, setup, serialization, output and drawing. The collection phase measures
formatting and retaining each result in memory. It cannot be compared with the
full game's printing phase. The Linux comparison here uses `./ziran run` like
the other LÖVE workloads. The full-game result above uses the packaged AOT player.

LÖVE.js ships Lua 5.1 without `goto` or BitOp. For the web pair only, the
packager expresses the five scoped loop continuations as single-iteration
`repeat` blocks and uses the same Lua arithmetic for integer flags in both
players. The report identifies this source variant. Keep comparisons within a
target. Linux, Wine and Android retain the original jumps and BitOp calls.
The same checkpoint digest applies to every target.
