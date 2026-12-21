# Lua library reachability

Run `ZIRAN_BUILD_JOBS=1 ZIRAN_TEST_JOBS=1 python3 tests/compiler/lua_reachability.py`
with the current shared compiler and runtime already built. Inputs live in that
test and in the existing `lua-total`, `core/math` and `hello.tsx` examples.
Images use the normal SDK `build/` directory. Gzip uses Python's default level
with `mtime=0`; byte counts include the complete saved ZX01 image.

The owner reported 325,188 bytes for `return 42`, 325,280 for `print(42)`,
325,560 for a numeric loop and 325,448 for a small table/string example, each
with 361 functions. These are historical measurements, not a controlled
comparison with the evolving module tree below.

## Export-demand milestone

The compiler traces pure C99 export construction only when its slot is
demanded. Unknown calls and reads remain in their original initializer order.
The C declaration prefix starts after its guard branch, independent of guard
instruction count. Lua's conservative closed-root proof can omit base/string
bootstrap families, and math is opened when named, dynamically accessible or
observable by a host hook. The math callback array is constructed inside the
math family instead of in file-scope initialization.

Measured locally on 2026-12-21. Compatibility-module error-position work was
concurrent, so these numbers characterize the tested tree rather than isolate
every source revision's contribution.

| Program | ZX01 bytes | Gzip bytes | Functions |
| --- | ---: | ---: | ---: |
| Scalar return | 23,104 | 12,205 | 25 |
| Print | 274,716 | 140,920 | 290 |
| Numeric loop | 48,060 | 25,243 | 61 |
| Table/string return | 199,912 | 103,911 | 217 |
| String methods | 275,852 | 141,550 | 295 |
| Captured mutable local | 292,080 | 150,136 | 309 |
| Explicit math | 320,708 | 162,548 | 358 |
| Dynamic globals | 689,044 | 351,841 | 785 |
| Function environment | 689,044 | 351,833 | 785 |
| Caught error | 276,696 | 141,937 | 294 |
| Shadowed math | 280,028 | 143,488 | 295 |
| Missing dynamic key | 688,912 | 351,761 | 785 |
| Deleted math binding | 689,032 | 351,845 | 786 |
| Imported module/startup write | 689,240 | 351,848 | 787 |
| Startup override | 322,500 | 163,375 | 363 |
| Returned Lua closure consumed by TS | 288,320 | 148,315 | 309 |
| C99 module consumed by TS | 1,300 | 687 | 7 |
| Existing lua-total | 305,720 | 156,748 | 319 |
| Existing core/math | 421,808 | 212,049 | 481 |
| Existing hello.tsx | 776 | 456 | 4 |

All listed Lua/C99 consumer images had zero live `native` instructions.
All headless consumers passed saved-image execution and normal native
executable execution. Scalar, loop and string return values additionally
passed public `zx_export` checks with both interpreted and fully bound AOT
bodies. The AOT harness rejects any missing native body. Every image passed
the independent ZX01 wire/SSA verifier; that verifier does not claim complete
semantic verification. `hello.tsx` was encoded and independently verified
without opening a renderer.

Before export-demand spans, the non-Lua C99 consumer measured 1,672 bytes and
10 functions; it now has 1,300 bytes and 7 functions. Its effectful factory,
factory-produced callback and source-order prints remain, while the unused
bound callback is absent. `hello.tsx` stays at 776 bytes and 4 functions.

Dynamic environments deliberately retain their observable families. A live
native binding conservatively demands exports on reachable C modules, and
service callback ABI roots remain live. Compiler-only initializer spans do
not change ZX01 wire bytes, opcodes or runtime execution mechanisms.

The scalar image still includes Lua environment/pack/closure bookkeeping;
removing unobservable closed-root bookkeeping is a separate measured step.

Published implementation pins: compiler
`da3d3436360907e6f78f9aa00c83656238662607`, Lua module
`4885c0ea75bb38bfc61915ec38bf9d177626aa61`. The module's concurrent
error-position changes are being published separately by their owner.

Local gates passed: string differential (93 LuaJIT and 10 Lua 5.1 cases),
table differential (48 and 1), math differential (456 and 6, plus TS/Lua
receivers), all on interpreter and native, without known-gap exclusions.
The C99 reachability suite passed branches, formatting, function pointers,
callback machinery and dead-arm diagnostics. Runtime-policy self-tests and
standalone math gates passed, including 25,752 decimal and 51,780 radix
conversion vectors. The policy scanner reported 765 observations and zero
new observations; strict conformance remains incomplete. CI was not checked.
