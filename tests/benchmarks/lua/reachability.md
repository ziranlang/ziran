# Lua library reachability

Run `ZIRAN_BUILD_JOBS=1 ZIRAN_TEST_JOBS=1 python3 src/compiler/frontends/lua/tests/sdk/lua_reachability.py`
with the current shared compiler and runtime already built. Inputs live in that
test and in the existing `lua-total`, `core/math` and `hello.tsx` examples.
Images use the normal SDK `build/` directory. Gzip uses Python's default level
with `mtime=0`; byte counts include the complete saved ZX01 image.

The owner reported 325,188 bytes for `return 42`, 325,280 for `print(42)`,
325,560 for a numeric loop and 325,448 for a small table/string example, each
with 361 functions. These are historical measurements, not a controlled
comparison with the evolving module tree below.

## Private scalar roots and byte lengths

Measured locally on 2026-12-22 with compiler `68f4daa`. Proven scalar roots run
directly as zero-capture module initializers, preserving local debug scopes.
The frontend tracks Lua byte lengths separately from neutral text units through
local assignments, string concatenation and branch results with equal lengths.
Startup chunks and host environment hooks keep their observable environment.

| Program | Before this step | ZX01 bytes | Gzip bytes | Functions |
| --- | ---: | ---: | ---: | ---: |
| Unicode local print | 400 | 312 | 187 | 1 |
| Unicode byte length and equality | 97,740 | 444 | 280 | 1 |
| NUL and Unicode byte length | — | 348 | 204 | 1 |
| Concatenated Unicode byte length | — | 416 | 261 | 1 |
| Equal-byte-length branch result | — | 436 | 274 | 1 |
| Unchanged string length in a loop | — | 456 | 283 | 1 |

Fourteen byte-length cases passed saved and native execution and the independent
ZX01 reader. Their output also matched a fresh LuaJIT 2.1.1737090214 run. Cases
with changing loop lengths, unequal branch lengths, captured bindings, invalid
UTF-8 and unproven numeric concatenation retain the Lua adapter. Two startup
cases replacing `print` passed saved and native execution. Fresh Hello World
builds in C, Java, JavaScript, Lua, Python, TypeScript and TSX remained identical
at 172 bytes after removing the wrapper.

The complete 146-case reachability gate, shared library metadata and optional
compiler-package gates then passed with compiler `68f4daa`, including production
interpreter and native compiler-package providers. The host environment fixture
was checked structurally but deliberately not executed by that gate.

Compiler `39ae6d7` additionally preserves the selected scalar operand of `and`
and `or` when the left operand's truth is known. It keeps Lua's truth rules for
zero, NaN and empty strings, and leaves short-circuit evaluation intact.

| Program | Previously recorded bytes | ZX01 bytes | Gzip bytes | Functions |
| --- | ---: | ---: | ---: | ---: |
| Number or string fallback | 74,840 | 348 | 210 | 1 |
| Chained numeric logical operands | 9,224 | 420 | 259 | 1 |
| Different Unicode operand byte lengths | — | 448 | 273 | 1 |
| Unknown numeric value with known truth | — | 9,332 | 5,641 | 9 |

Twenty-three focused cases passed saved/native execution and the independent
reader after this step; nineteen logical cases also matched fresh LuaJIT output.
Fourteen proven logical images passed a 2 KB budget with no Lua package modules.
Unknown numeric values retain the number formatter, including signed zero;
unknown Boolean selection, changing loop values and unproven calls retain the
general Lua adapter. The full gates above precede this logical-operand step.

Compiler `0c81152` retains known truth through `not` and nested negation, including
unknown numeric values, zero, NaN, empty strings and nil. Twelve focused cases
passed saved/native execution and the independent reader; nine negated-truth
cases matched fresh LuaJIT output. Proven mixed logical results were 372–484
bytes with one function and no Lua package modules. Unknown Boolean selection
still retained the general adapter (74,724 bytes in the tested tree).

Fresh Sum images were 372 bytes for TypeScript and 452 for Lua; Greetings was
932 bytes for TypeScript and 102,508 for Lua. All four passed saved/native
execution and the independent reader, with matching outputs across frontends.

Lua module `0424502` calls its internal text and call-site metadata helpers
directly: their text or fixed tuple results need no Lua tail-request handling.
User callbacks and metamethods retain that handling. The expanded metadata
fixture passed saved/native execution, including tail-recursive `__tostring`,
numeric and invalid metamethod results, coroutine names and foreign collections.
Integer diagnostic boundaries, exact source lines and foreign argument positions
also passed saved/native execution; 256 numeric vectors passed through the
base, table and string libraries with one linked formatter.

The larger UI gap remains: the current Hello Window Lua image is 82,728 bytes
and 165 functions, versus the earlier 82,916 bytes and 168 functions in the
evolving tree. These are not an isolated comparison of this module change.
Its unknown returned value keeps the foreign-table adapters;
removing them requires a return/escape proof that also preserves returned Lua
tables and callbacks. These scalar results do not establish full size parity.
CI, installation and release were not checked or performed for these steps.

## Historical export-demand milestone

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
