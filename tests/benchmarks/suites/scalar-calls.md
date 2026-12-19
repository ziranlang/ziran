# Reusing Lua rule results across one helper call

A small Lua function that receives a byte can now reuse a boolean or numeric
answer when it calls one verified leaf function. ZX01 tracks up to 12 numeric
fields across the two closures. It resolves the live function on each lookup
and checks its code identity and both sets of captured values, including the
sign of zero. The caller keeps its own snapshot, so calling the leaf separately
cannot hide a change. No cached entry retains a Lua heap pointer.

The verifier requires an uninterrupted table lookup and a single numeric
argument. If the caller needs a number, every reachable leaf return must
produce one. Unknown targets, metamethod lookups, recursion, hooks, collection
and depth limits retain ordinary call behavior. The file format is unchanged.

## Isolated Shovey replay on Linux x86-64

The [samples and profiles](scalar-calls.json) use the same ZX01 image, AOT
library and Lua provider. Both runners link the same archive with one replacement
`value.c` object. The control restricts cache creation to the previous eight-field
leaf policy. Both builds use the new layout and validation code. This isolates
eligibility and does not measure all changes since the preceding release.

Fresh processes alternated order on CPU 31. The first pair warmed the system.
The next ten pairs gave these medians in milliseconds. Each replay used
`os.clock` for the phases and process resource usage for total CPU time.

| CPU time | Control | Expanded cache | Faster pairs |
| --- | ---: | ---: | ---: |
| Setup | 51.253 | 47.686 | 10/10 |
| Moves | 135.416 | 122.613 | 10/10 |
| Encoding | 55.092 | 53.721 | 10/10 |
| Output | 0.605 | 0.612 | 6/10 |
| Process | 273.571 | 254.349 | 10/10 |

Move CPU time fell by 9.5%. The timed and profiled runs all reproduced the
same 176 final boards as the [full campaign](shovey.md). The separate profiles
counted 1,706,300 and 1,184,066 compiled entries, with zero interpreted calls.
`ShoveyAnimal` fell from 280,943 entries to 99. `ShoveyBlockingDecoration`
fell from 95,193 to 34. Both runs allocated 151,579 objects and collected 52
times. The expanded policy added 7,560 accounted bytes. The cache occupies
840 bytes per eligible closure on this host. The [rendered game and direct
LÖVE comparison](shovey-scalar.md) used seven separate pairs.

## Correctness checks

The Lua suite passed 271 behavior cases. Lua 5.1.5, portable ZX01 and AOT
agreed on 21 additional output lines covering all byte inputs, capture and
helper replacement, table growth, garbage collection, signed zero, missing
fields, effects, recursion, invalid comparisons and debug hooks. A separate
address and undefined behavior sanitizer check exercised invalid branch
entries, register aliases, arities, receiver flags and return type proofs.
