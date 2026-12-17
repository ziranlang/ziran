# Reusing typed expressions before serialization

The first [ZX04 experiment](README.md#0-find-the-first-lost-optimization)
works with the existing ZX03 readers. **Keep the current format for this
change.** A second use can already name the first result by its SSA number.
No new instructions, loader assumptions or backend changes are required.

## Where the extra work entered

A temporary C99 module exposed a byte scan and a mutator to both Lua and
TypeScript. The scan counted ASCII digits in a checked slice of eight bytes.
`norm_i32` in `src/compiler/c99/lower.c` emits a mask of `4294967295` for
each signed normalization. In the scan loop the linked operations led to
five identical masks in one basic block. Each had its own constant and box
in the saved graph. The reader aliases each box to its input but expands
each constant into another executable instruction.

The compiler now reuses a result only when the opcode, result type and all
operand words match within one block. The 128-entry table keeps graph offsets
so that resizing the graph cannot invalidate an entry. A collision replaces
an entry after an exact comparison. A miss only costs an optimization.
The mask now appears once. The loop body has 37 graph instructions instead
of 45. The scan function has 133 decoded instructions, down from 144.
The five normalizations still execute. Whether their inputs are already in
range is the next question for integer analysis.

For an independent numeric example, TypeScript evaluated `(x * 3 + y)`
three times in `sample(x, y)`, returning its square plus itself. A fresh
`inspect --graph` and the generated C both showed the change.

```text
Before    a = x * 3 + y    b = x * 3 + y    c = x * 3 + y    return a * b + c
After     a = x * 3 + y                                      return a * a + a
```

Over 300,000 calls with `x = i % 41` and `y = i % 11`, both returned a sum of
1,667,981,770. The function went from 15 to 9 decoded instructions. The native
numeric entry retained one multiplication by three and one addition of `y`.

In Shovey's `rules.ShoveyByte`, both halves of a hexadecimal byte use the
keys `ShoveyDigit`, `string` and `byte`. In block 4 the graph went from six
text constants to three and from 51 instructions to 45. All six Lua lookups
and four calls remain. The generated C reuses the keys. The table contents
can change after the first call. The profile counted 253,440 entries to this
function in both images. Entry counts alone do not measure block executions.

## Checks and measurements

The campaign used Shovey `13ed19e0e2b20b10aba621b39d9dea96c6d41a71`.
A temporary compiler input overlay called `replay.verifyCampaign` with
`test_support.campaign()` from the tests directory. It used the game's own
rules, solutions, approved boards and save encoder. All 25,792 actions across
176 levels matched. The serialized level rows reproduced SHA-256
`9bb4ad0d3fcc6946ea507fd7c52633dd22dff07d0ce05b20754e97364f3ea7de`
from the [validated campaign](https://git.waozi.xyz/ziran/ziran/raw/commit/e4dd162132c39314cbe1fd6625b608f2bcaacf07/site/assets/shovey-phases-linux.json).
The image shrank from 559,016 to 552,556 bytes.

Nine alternating baseline/candidate pairs per row ran in fresh processes on
Linux x86-64, Ryzen 9 9950X, logical CPU 31. Each timing includes startup,
execution and output capture. Every output matched byte for byte. Both AOT
packages used the same packaging compiler, runtime and Lua provider. Profiles
were collected separately. The SDK had concurrent edits, so the exact artifact
hashes below identify the comparison. These are isolated diagnostics. The
[full rendered game contract](acceptance.md#linux-shovey-performance-contract)
requires a separate comparison with stock LÖVE.

| Median elapsed time       | Before (ms) | After (ms) | Faster pairs |
| ------------------------- | ----------: | ---------: | -----------: |
| Campaign AOT              |     447.046 |    433.566 |          9/9 |
| Campaign portable         |   1,189.295 |  1,179.589 |          5/9 |
| TypeScript probe AOT      |      18.711 |     17.031 |          9/9 |
| TypeScript probe portable |      63.795 |     54.243 |          9/9 |

The AOT campaign median decreased by 3.02%. Portable campaign results were
mixed. The TypeScript probe includes the scan checks and is dominated by
repeated arithmetic. It cannot establish a speedup for byte access alone.

The AOT campaign profile recorded 1,800,602 compiled entries in 95 game
bodies and four test bodies. The TypeScript probe executed four entry-module
bodies and six C99 module bodies. The Lua probe executed two entry-module
bodies and the same six C99 bodies. All three profiles recorded zero
interpreted entries. Host services are outside these counts.

The scan checked zero-length slices, offsets, the final byte, invalid bounds
and a callback changing a digit to `255`. The same slice counted three digits
before the callback and two afterward. A Lua metamethod returned a different
value on each read, and a callback replaced itself between calls. Both effects
remained observable. Signed zero, NaN, reversed operands and branch-local
values matched on reopened images and AOT. The independent web reader
accepted all five candidate images and the web runtime matched the numeric
edge cases.

`make check` and `tests/zxv/run.sh` passed. The conformance sample with
`--limit 16 --iterations 24` passed 2,548 checks. One negative TypeScript
case, `bad-discriminant`, expected TS2353 first. Both frozen compilers
reported TS2322 followed by TS2353. The mismatch precedes graph emission.

## Reproduction data

SHA-256 digests for the compiler that wrote each image, the shared runner,
the two campaign images and their packaged AOT libraries follow in that order.

```text
baseline compiler   195f22fa34966adaa74a64de0960a9bbc247433b15a80fafbfa95578ce35a215
candidate compiler  b564c2b76455e36ceff2f89d68a234afc6f59ac40f23b380fec64cf09fdde62f
runner              869db4e27917258f30596b28817dee4075f9c604f49d92c768c415322149658d
baseline image      4e6ed17ba5699cf5bc918eff1dbbc0e6c77dc5aa3de954da0d05062b22a4ed78
candidate image     022f172a301413422bdb40c922b451fc8c220882b311e0e7d7e4a01705ca196a
baseline library    ca60593a6f28f838d019769ab736432f3f400d13d490bc71b84dd408080e695b
candidate library   5a0e1cd9f0869556f64ce087a227fcd7ad498de57f9db1e8a2cbebbd89a1e92d
```

Elapsed milliseconds in pair order, with the baseline first in odd pairs
and the candidate first in even pairs.

```text
campaign-aot       baseline  458.625 443.142 446.200 447.046 444.799 455.264 449.479 449.999 445.262
campaign-aot       candidate 444.171 433.566 431.595 428.767 437.236 434.722 426.872 436.112 431.064
campaign-portable  baseline  1186.157 1306.389 1211.715 1193.637 1173.681 1171.049 1172.295 1189.295 1197.334
campaign-portable  candidate 1227.715 1293.129 1177.044 1162.481 1185.823 1172.064 1179.589 1170.361 1182.219
ts-aot             baseline  19.440 18.768 18.638 18.594 18.513 18.711 18.381 18.816 19.023
ts-aot             candidate 17.278 17.101 16.928 17.031 16.761 16.838 16.718 17.180 17.092
ts-portable        baseline  63.547 64.333 63.795 63.543 64.952 63.300 63.242 64.846 63.977
ts-portable        candidate 54.243 53.867 54.794 54.406 53.760 53.949 54.336 53.916 54.468
```
