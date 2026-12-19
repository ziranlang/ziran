# Shovey after the Lua classifier change

This archived capture predates the [17 December comparison](shovey-current-20261217.md). The report and phase links below point to this batch’s original commit.

ZX04 won all seven alternating pairs on Linux. The launch-to-exit medians
were **688.601 ms for ZX04 AOT and 1,360.766 ms for LÖVE 11.5 with LuaJIT**.
The ratio was **1.976×**. Only pair six reached 2×. At the measured LÖVE
median, ZX04 would have to save another 8.218 ms to reach the target.

## Rendered Classic 1

The [26 metrics and raw runs](https://git.waozi.xyz/ziran/ziran/raw/commit/01dfceff5ad219f3baadd46df46034d393507a22/site/assets/shovey-benchmarks-linux.json)
include all 14 launches. Each finished 51 moves at cell 226 in 176 frames,
including 75 result frames. Every checkpoint matched the
[previous batch](shovey.md). LuaJIT was enabled in all seven LÖVE runs.

| Median per run                         |        ZX04 |        LÖVE |
| -------------------------------------- | ----------: | ----------: |
| First completed draw (ms)              |     273.104 |     381.163 |
| Campaign JSON load (ms)                |      19.313 |       6.478 |
| Atlas JSON load (ms)                   |      27.121 |       4.969 |
| Winning move handler (ms)              |      37.905 |      20.914 |
| Sum of measured move writes (ms)       |       5.545 |     245.288 |
| Launch to exit minus those writes (ms) |     683.095 |   1,114.213 |
| Peak process RSS (bytes)               | 223,133,696 | 266,362,880 |
| Payload (bytes)                        |  35,884,788 |  26,608,968 |

Subtracting the writes from each run gives a 1.63× ratio. This diagnostic
still includes rendering and other I/O. The payload was 9,275,820 bytes
larger on ZX04. Its winning move handler took 16.991 ms longer.

The separate execution trace recorded 407,626 compiled calls across 704
root runtime functions and zero interpreted calls. The JSON decoder entered
`peek` 85,010 times and `skipSpace` 76,349 times. Counts measure frequency,
not time. The CPU profile recorded only 101 samples with 310 overruns.
The heap accounted for 27,442,272 bytes and 132,661 allocated objects.
Eleven collections took 8.880 ms in total.

## All 176 levels without drawing or saves

LÖVE finished the campaign faster in every pair. The scored runs took
**362.332 ms for ZX04 and 235.088 ms for LÖVE** at the median. Each engine
produced the same 176 final boards in every run. The
[separate instrumented replay](https://git.waozi.xyz/ziran/ziran/raw/commit/01dfceff5ad219f3baadd46df46034d393507a22/site/assets/shovey-phases-linux.json)
uses a monotonic timer around each phase. These medians are independent.

| Phase (ms)  |    ZX04 |   LÖVE | Extra time on ZX04 |
| ----------- | ------: | -----: | -----------------: |
| Board setup |  46.538 | 12.145 |             34.393 |
| Moves       | 121.059 | 33.508 |             87.550 |
| Encoding    |  50.962 |  9.028 |             41.934 |

Move processing remains the largest absolute gap. The [controlled CPU
comparison](scalar-calls.md) isolates the effect of the classifier change.
Both engines ran faster here than in the 14:16 batch, so the difference
between batches cannot be attributed to that change alone.

## Inputs and verification

The run started from Shovey `70207252629f` and the LÖVE module `f45e2e462e53`,
both clean. The SDK reported `e6decbaf7eda` with local changes in its tracked
input scope. The host used private Xvfb, software GL, audio and ext4. The
[archived report index](https://git.waozi.xyz/ziran/ziran/raw/commit/01dfceff5ad219f3baadd46df46034d393507a22/plans/zx04/suites/run-status.json) records the SHA-256 hashes of the 15:22 UTC
reports and preserves the 14:16 data. The phase report also records its parent
report hash and the complete board digest.
