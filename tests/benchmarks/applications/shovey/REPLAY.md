# Shovey game-logic replay

The [21 December Linux comparison](../../../../site/assets/shovey-replay-linux.json)
measures CPU time for the same 176 boards and 25,792 actions. The
[compiler](https://git.waozi.xyz/ziran/ziran-compiler/commit/6f58cd1e02154c50207ab01ac159e89d359d3377)
passes a hint for named ASCII fields to the
[Lua module](https://git.waozi.xyz/ziran/lua/commit/2da2d86561ca075ba5b18c1ff9b6fb5d8aa115a7).
The module checks the table and key before reusing the slot.

Median CPU time fell from 14,349.262 to 11,705.415 ms, an 18.42% reduction.
Stock LÖVE 11.5 with LuaJIT used 116.232 ms. Ziran used 100.71 times that
amount. The seven pairs of rendered runs use a separate launch-to-exit clock.
Only those rendered runs determine the full-game result.

## What the samples measure

Each of the six rounds contains one sample per participant in the recorded
order. All six orders occur exactly once. The baseline, candidate and LÖVE
therefore ran twice in each position on logical CPU 4. Every run checked the
complete SHA-256 digest of the 176 final board lines, including the trailing LF.

`cpu_ms` records campaign decoding, board setup, playing the moves, saving
state and their sum. Each column uses its own median. The median of the totals
can differ from the sum of the four medians. The harness uses process CPU time
from `os.clock()`. The timed sections exclude file reads, launch, rendering,
printing the checkpoints and shutdown. See `measurement.phase_definitions`
for the exact limits of each section.

## Build attribution

The candidate compiled 914 native functions, including 785 from C modules,
127 from game Lua and two from the harness. The baseline compiled 913, with
one fewer C function. These counts tell us which bodies were compiled.
Execution counts require separate instrumentation.

The report identifies both images, compilers and executables, plus the stock
LÖVE executable, archive, harness and input files by SHA-256. The baseline
and candidate came from a shared working tree. Revision links identify the
relevant source changes. The artifact hashes identify the actual builds.

## Validation and import

Run these checks from the repository root.

```sh
python3 -B tests/benchmarks/applications/shovey/replay.py validate site/assets/shovey-replay-linux.json
python3 -B tests/benchmarks/applications/shovey/test_replay.py
python3 -B tests/benchmarks/applications/shovey/replay.py import public-report.json new-report.json
```

The importer validates a public report and writes normalized JSON to a new file.
It never overwrites an existing file, builds a compiler or runs a benchmark.
Validation checks participant sets, sample order, balanced positions, full state
digests and prefixes, finite positive timings, phase totals, function counts,
hash formats, harness/input agreement, evidence limits, the sample checksum and
recomputed summaries. Phase totals allow 0.0021 ms rounding error for separately
rounded columns. Unknown fields, duplicate JSON keys and common private-path
markers fail. The checksum detects accidental changes. It is not an authenticity
signature.

The regression tests pin the original sample order, digests and build identities.
The six-round design requires every permutation. A three-round design requires
each participant to occupy each position once. The
[direct comparison](replay-comparison-linux.json) and
[length lookup](replay-length-of-linux.json) batches retain their own inputs,
three-round orders and summaries. The public page shows the current batch.

## Evidence limits

The original run recorded LÖVE 11.5-3 and LuaJIT 2.1.1761786044. Each stock run
checked that JIT was active. The logs include CPU affinity and package hashes,
with no CPU model or separate hashes for individual shared libraries. The
original executables, images, stock installation and per-board output were
discarded. Validation can recheck the saved measurements and attribution, but
cannot rerun these particular binaries.
