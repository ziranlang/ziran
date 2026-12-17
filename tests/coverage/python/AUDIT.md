# Python inventory audit, 17 December 2026

The completed full979 reference run is retained at
`/var/tmp/harmony/coord108-python979-20261216/report.json`, managed command
`41095c03ab39acd32f7328529c0b558429f7`, source commit
`e0c47f7293c569894e916427a41b1540f3a0fa4a`.
It compiled all 979 associations; terminal execution passed 964 and failed 15;
portable execution passed 818 and failed one (GUI cases do not run there).
Its fixtures target 524 of 686 IDs, leaving 162 untested. These are retained
measurements, not a passing aggregate after subsequent fixes.

The separate 382-program, 994-association run completed on 17 December as
managed command `52785fdfc1be0a92ceda3fb45fef3d7b7b51`. Compilation passed
994 associations; ZX and native execution each passed 985 and failed nine;
portable execution passed 824 and failed nine. The command exited zero while
the report recorded failures. Its fixtures target 527 of 686 IDs, leaving
159 untested. The nine failing associations come from eight programs:
`dataclass_custom`, `dataclass_defaults`, `dataclass_inheritance`,
`dataclass_options`, `typing_deferred` (two IDs), `enum_errors`, `errno_aliases`
and `lookup_errors`. They fail on all three execution backends.

That immutable report is
`/var/tmp/harmony/python-full994-20261217/report.json`, SHA-256
`abeb487c5fcfb5b2d9ee074e33ce46592fe9eff1d0eb55805d3bffd75fb84404`.
Its source capture SHA-256 is
`2a26cec3364a96b50044b759465de994db0edcb810524aeb5ed47521780df988`;
the compiler SHA-256 is
`8d16cdb527007ef6e93aa8e013b8fba0339262a00d4801c596ca731960d13c72`.
Inputs were checked at capture, and frozen execution artifacts and SDK imports
remained stable. The run took 3241.77 seconds, with a maximum child RSS of
1,003,792 KiB. It captures an intermediate native-call implementation and
excludes the subsequent float representation changes. It does not replace the
historical 979 results or establish compatibility for the remaining IDs.

The later focused numeric gate `a0d1f7a42f2ec2e7c2a955928c81616000a8`
finished successfully with 18 checks. All nine unchanged core workloads and
work budgets passed. Four real CPython programs (`probe`, `float_identity`,
`import_colorsys` and the core `color` client) matched ZX, native and portable
execution: 12 program/backend comparisons. Three mixed TypeScript/Python
checks and a separate two-runtime check retained typed numeric results,
independent Python float identities, immutable metadata descriptors, signed
zero, NaN, `valueOf` and unmodified `Number.prototype`. A further color heap
check matched CPython with a complete allocation trace.
The ZX checks set `ZIRAN_ZX01_JIT=0`; this gate does not compare JIT modes.

The receipt is
`/var/tmp/harmony/python-integral-float-20261217/gate8/report.json`, SHA-256
`920ec90ac12ae4993f45cf08151bdccdc3e7f041fb00cbae0f3ec8759ded6e89`;
its source capture is
`8d25733719122edf063ceef05fa5051e2d918fafcc32fd3d9c5de0258f0ce92e`.
Compiler, runtime, native headers, portable worker and imported SDK sources
were frozen and checked for stability. The compiler SHA-256 is
`987ce3b5db152a1c71a4e5095107d49a885fcdc5a991ea097fc0033f5d578a7b`.

Explicit Python floats reuse ZX's existing boxed Number representation.
Shared C99 numeric adapters carry the float factory in each binding or
constructed object; ordinary typed exports remain numeric. Literal constants
are shared within a compilation unit, with signed-zero bits kept distinct.
Retained references to existing Object builtins avoid temporary method
argument arrays during float construction. The color diagnostic allocated
4,026 objects and 544,096 bytes; the preceding focused gate allocated 4,107
objects and failed the unchanged allocation budget. These are different
recorded source checkpoints, including mapping initialization changes, not
an isolated performance comparison. Earlier failed gates remain retained.

This focused result does not replace the failed 994-association aggregate.
The source inventory remains 527 targeted IDs out of 686, with 159 untested.
Constant folding, float subclasses, several signed-zero arithmetic cases,
remaining module float-producing APIs and integral float identity from JSON
parsing remain gaps. The public `opcode` and `dis` modules are not established
by `_opcode` introspection fixtures.

The two shared failures in the earlier 979 run were array slice deletion and
Tcl double widget option values. Array deletion now normalizes the slice through
the shared C99 Python slice implementation, then mutates the existing byte storage in descending index
order. Tcl option queries inspect the public Tcl 8.6 object type before decoding
a double; numeric-looking strings stay strings. CPython 3.13 reported a native
Tcl double after `Progressbar.step(5)`. No integer-string conversion was relaxed.
Reuse: existing array byte splice, `modules/python/py_slice.h` (PSF-licensed
semantics and shared range normalization), and dynamically loaded Tcl 8.6
public object ABI; no additional runtime or library was introduced.

Focused commands `d05192b3bde2d6496f3dfc0387b153e49c7f` and
`2b81b79a1ef0e39db4d6f70aa598dc54a317` both finished successfully under the
shared benchmark lock. Original `array_inplace` and `tk_themes`, plus new
`array_delete_slices` and `tk_progress_scalar`, match CPython on ZX and native
execution; the two array programs also match on portable execution. GUI checks
used private Xvfb displays. Receipt and scripts are retained outside Git at
`/var/tmp/harmony/python-twofix-20261216/receipt.json` and
`/var/tmp/harmony/python-twofix-{check.py,hosts.mts}`. This is four ZX, four native
and two portable program comparisons, not a rerun of the complete suite.
The inventory denominator and 162 untested IDs are unchanged. The two regressions
add associations for already covered IDs. Remaining Tcl result kinds, full Tk
object typing and the untested inventory are not established by these checks.

The descriptor prerequisite milestone binds class-assigned Python functions,
including inherited `__hash__` methods, while leaving assigned builtin functions
unbound. Constructor values for `property`, `staticmethod` and `classmethod`
share the portable `python/descriptors.c` entry; no separate runtime was added.
The reuse decision and checked CPython 3.13.5 sources are recorded in
`modules/python/DESCRIPTORS.md`.

Focused command `82680e60afc359c5319b77fffebe9f22b7c4` passed six independent
frontend constructor programs. New `class_callable_assignment` and existing
`class_methods` each matched real CPython on ZX, native and portable execution:
six program/backend comparisons. Bindings, formatting and all nine `check:core`
workloads and work budgets passed. Statistics used 944 interpreted calls.
An earlier gate (`1907108740f9db64c400eab19e275679c1eb`) failed that budget at
965 calls because an internal `$property` marker incorrectly linked the new
builtin. The internal marker is now `$isProperty`; the builtin remains distinct.
The failed receipt was retained. Evidence, source hashes and successful package
verification receipts are outside Git in
`/var/tmp/harmony/python-descriptor-milestone-20261216/`.
Only the six new descriptor example rows were added to the library evidence;
previous module and aggregate results retain their original hashes and scope.
These fixtures cover existing feature IDs. The 686-ID denominator and 162
untested IDs remain unchanged; custom descriptors and metaclasses are not
established by this milestone.

The initial checked-in `site/coverage/python.html` snapshot contains **686
feature IDs**, of which **469 passed and 217 were untested**. It records 588
passing cases, not 931. The reference remains CPython 3.13.5; neither the
inventory denominator nor its IDs were changed for this work.

| Inventory category | IDs | Passed in that snapshot | Untested |
| --- | ---: | ---: | ---: |
| Grammar nodes and operators | 92 | 92 | 0 |
| Builtins | 144 | 140 | 4 |
| Standard library modules | 290 | 77 | 213 |
| Tkinter and themed Tk exports | 156 | 156 | 0 |
| Selected packages | 4 | 4 | 0 |
| Total | 686 | 469 | 217 |

The four builtin gaps are `builtin.breakpoint`, `builtin.compile`,
`builtin.eval` and `builtin.exec`. The other 213 gaps are the standard-library
IDs marked untested in that snapshot, including platform-specific modules.
They remain in [inventory.json](inventory.json).

At the start of the implementation audit, existing fixtures named 521 distinct
inventory IDs. That includes 52 standard-library IDs absent from the page's
passing set, leaving 165 IDs without fixtures. A fixture's presence is not a
functional pass. A complete reference run is required before replacing the
page's aggregate result.

The first complete reference run of the 369-program tree exercised 972
fixture-to-ID associations and 523 distinct feature IDs. It finished with
**967 passing cases and five failing cases**, corresponding to **519 passing
features, four failing features and 163 untested features**. The four failing
features were `With`, `AsyncWith`, `Yield` and `stdlib.contextlib`: two fixtures
failed to compile because generator lowering encountered duplicate synthetic
catch bindings. This is a failed aggregate, not a clean replacement for the
page. Its managed job was `21530256ccca3401aec0ef58944fc0259c11`.

The frozen report is `/tmp/ziran-python972-current.json`; its capture SHA-256
is `c2782128afdb6e13c5ae1ab754153169501cb0dddebb3d44a6b2d2de73a2fce3`.
The capture validated source inputs before and after freezing and recorded
stable compiler artifacts and imports. The subsequent compiler fix gives
synthetic catch bindings distinct names per statement and phase. Both failing
fixtures and a new nested/sequential generator regression match CPython
3.13.5 on ZX and portable execution. Those focused checks do not replace the
failed full aggregate.

With the exact-integer, wide BLAKE2, MIME and generator regression fixtures,
the source tree has 373 programs, 979 fixture-to-ID associations and 524
distinct fixture targets, with no unknown IDs. There are 162 IDs without
fixtures: 158 standard-library entries and the same four builtins. These are
source inventory counts, not replacement passing totals. MIME adds one
previously untested feature; the other tests exercise existing feature IDs.

The focused 14-program regression job
`71c95f2dfe41e945c39b81c6b4e95629e6ea` passed exact CPython comparisons on ZX
and portable execution, including existing exception behavior, 49 integer
outputs, 252 BLAKE2 parameter results and 33 MIME outputs. A separate current
loop-JIT check (`d6184212cdc02ef8a6e4b7d7e7bd4dc86ebb`) matched the integer
outputs with one compiled loop, two entries and 7,164 native iterations.
The native follow-up `0cc1f68529adeb80287bad9bae7eecac3dd5` also passed the
integer, BLAKE2 and MIME fixtures and all three generator/context regressions
against CPython 3.13.5. Its loop-JIT execution again recorded one compiled
loop, two entries and 7,164 iterations. Evidence is retained in
`/tmp/python-int-mime-native-AvEVmU`.

The complete SDK example job `3191c4fcfb05287f128deb25ffc62dd3fe7d` passed
432 independent entry/frontend cells and all six 72-entry aggregate programs.
It also passed the six direct HTTP MIME examples. These SDK examples use
Python, TypeScript, JavaScript, Lua, C99 and Java; their generated evidence is
in [the example matrix](../../../examples/python-libs/MATRIX.md). The HTTP MIME
core and Python MIME adapter also passed all six identical frontend images
on Linux and the production C/Wasm Web runtime in headless Chromium. This
cross-frontend evidence is separate from the 979-case Python reference suite.

This lane adds independent `_sha3` and `_blake2` streaming fixtures, rather
than removing unsupported entries or counting import success. Their hash
results, mutations, copies, parameter boundaries and errors are compared with
CPython. The exception-subclass fixture is a regression check for already
listed builtin IDs. The separate six-frontend SDK example inventory counts
import-table rows and builtin support entries; it is not the 686-feature
Python compatibility denominator.

The inventory SHA-256 at the initial audit was
`4a0a044dd9f24edc8b3b9665fb56884983e404239e536ffaebfb86ec4ab11051`;
the page SHA-256 was
`37d50c9e4e2617d01a5789b0d831f5e1de52f34d014578055a91eaf2065e977d`.
The complete initial 217-ID list is retained in
[initial-untested.json](initial-untested.json), with the snapshot hashes and
summary. The source-fixture comparison is also retained in the task's
`/tmp/python-inventory-audit.json` evidence artifact.
