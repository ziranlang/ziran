# Reducing the cost of Shovey moves

**Applying 25,792 actions used 8.05% less CPU time.** The median fell
from 219.136 to 201.499 ms in 12 alternating pairs. All 12 pairs improved.
Each run produced the same 176 level rows as the [matched game comparison](shovey.md),
including every encoded board. This isolated replay has no LÖVE participant,
rendering or disk saves. It cannot establish a new launch-to-exit ratio.

## What changed

Many small Lua functions read a table field, take a remainder and compare the
result. The generated C previously entered a general Lua frame for these
functions. The [reader](https://git.waozi.xyz/ziran/ziran/src/commit/1e1a464dbb3cfafb08e6438333da2d93eece53ec/src/compiler/byte_reader.h) now checks the live
field and both operands before using the runtime's floor modulo operation.
On a failed guard the normal function executes from its entry. The reader
has performed no observable writes or metamethod calls at that point.

The [scalar cache](../../src/zx/lua_scalar.h) also accepts division and modulo
when both operands are proven numeric. It checks the byte argument and
revalidates captured numeric fields, including the sign of zero, before
reusing a result. The image format, game code and provider stayed unchanged.

## Measurements

[Raw samples, profiles and SHA-256 digests](move-samples.json) use Linux x86-64
on a Ryzen 9 9950X, pinned to logical CPU 31. The SDK checkout was changing.
The two runners used the same archive with only the object containing the
scalar proof rebuilt for each header. Within each workload the two packages
had identical launch settings, image bytes and provider binaries. For the game,
the CLI and standalone zx2c emitted identical function bodies for each version.

Process medians in milliseconds include startup and output capture. Each of
12 rounds rotated the four AOT configurations by one position, then alternated
the order of the two portable configurations. All outputs matched byte for byte.

| Workload | Original AOT | Cache only | Reader only | Both | Portable before | Portable after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Shovey replay | 445.872 | 442.985 | 427.570 | 425.246 | 1,217.161 | 1,202.486 |
| Calendar | 52.548 | 52.617 | 29.747 | 29.262 | 111.031 | 111.987 |

The reader accounted for most of the AOT gain. Both changes together reduced
AOT elapsed time in all 12 rounds for each workload. Portable Shovey improved
in 11 rounds. Portable calendar improved in only four and its median regressed
by 0.86%. The game library grew from 1,264,696 to 1,277,032 bytes.

For the separate CPU measurement, the test entry called
`replay.verifyCampaign(fixture.campaign())` with Shovey's `test_support`.
An in-memory overlay summed `os.clock()` deltas around each solution loop,
excluding board loading, encoding and printing. Each side used the same timed
image. The process measurements above used an image without the clocks.

The calendar control scanned years 1 through 1,200 starting on weekday zero.
It tested Gregorian leap years using the year modulo 400 and computed
`(start + day - 1) % period.week` for every valid day, with a seven-day week.
It matched Lua 5.1.5 on 125,226 weekend days, 291 leap years and final weekday
zero. A separate 359-line comparison against Lua 5.1.5 passed in both modes
before and after the change. It covered negative and fractional operands,
signed zero, infinities, NaNs, field changes, table replacement and rehashing,
metamethod side effects, coercion, errors and forced collection. All 271 Lua
behavior cases passed on each of the three suite backends.

## Work remaining in the action loop

Separate diagnostic builds counted executed helper sites in the emitted C
inside `replay.verifyCampaign` from `L105` up to `L149`, including nested
calls. Compilers can inline these helpers. Their counts do not measure time.

| Helper site | Before | After |
| --- | ---: | ---: |
| General frame entry | 489,545 | 246,132 |
| Heap safepoint | 12,668,618 | 11,084,361 |
| Lua fetch | 4,917,350 | 4,450,228 |
| Guarded field read (`zx_builder_get`) | 1,252,901 | 1,627,365 |

The neighbor check avoided all 68,874 general frames. The open and closed
door checks avoided 94,255 together. Lever color went from 80,369 to 317.
Across the whole replay, 95 game bodies recorded 1,800,598 compiled entries
before and 1,706,296 after. Four harness bodies recorded four compiled
entries each run. Neither profile had interpreted entries. Native provider
work is outside these counts. Both runs allocated 151,562 objects, peaked at
17,554 objects and collected 52 times. Accounted bytes rose by 2,232.

Next, isolate repeated field reads across calls while preserving mutations.
The remaining 4.45 million Lua fetches and the increase in guarded reads make
this worth measuring. Recheck moves, setup and encoding against stock LÖVE
in a fresh matched batch before deciding how much of the game gap has closed.
