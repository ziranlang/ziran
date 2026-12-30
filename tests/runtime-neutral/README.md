# Language-neutral runtime requirement

Status: **incomplete**. A passing ratchet does not mean ZX is language-neutral.

ZX has one current, evolving ZX01 specification and preserves its magic and
revision. The execution engine must implement only explicitly specified neutral
mechanisms: typed arithmetic and memory, values and storage, calls and declared
imports, exceptions and lifetimes. Frontends lower syntax and select operations.
Compatibility modules own each language's conversions, names, defaults, errors,
indexing, object model and standard APIs. Renaming an operation, moving it behind
a generic dispatcher or recording its current implementation does not remove
language policy.

This requirement covers every frontend, including JavaScript/TypeScript, Lua,
Python, Java and C. C99 implementation syntax, UTF encodings, IEEE arithmetic,
caller-owned numeric state, explicit function calling conventions, dictionaries
used internally and host I/O contracts are mechanisms. JavaScript coercion or
prototype lookup, Lua metatables and multiple-result rules, Python whitespace or
special-method rules, Java exceptions chosen by its adapter and C language
conversion rules are policy. A neutral operation must specify its types and
behavior without selecting a source language or a language compatibility object.
Invoking an already selected function with explicit receiver and arguments is
a host mechanism, including `Reflect.apply` in the browser. Exposing that
JavaScript API, selecting its standard-library targets or dispatching conversion
hooks remains policy and is observed separately.

Shared numeric algorithms belong in the C99 math core first. They accept C
scalars, buffers and caller-owned state without runtime values or frontend
coercion. Compatibility layers convert inputs, call that core and apply their
own output/error policy. The existing `math/native.c` and `math/range.c` are
value-facing adapters; they are scanned, but are not classified as algorithms.
These adapters also have a narrow checked marshalling API surface: generic
coercion calls and direct tagged-value storage inspection fail unconditionally.
They have no exemption from the language-policy scans. The `special.c` bridge
may only register the reviewed scalar functions. The gate checks the complete
bridge, including both typed libm wrappers, before recognizing its registrations.
Additional statements, other callbacks or access to runtime values invalidate that
recognition. The gate also compiles and runs the `special.h` kernels without ZX.
All other math C99 files,
including nested newly added files, reject runtime-value dependencies even if
they appear in the historical inventory. Standalone C99
kernel correctness and each adapter's API coverage are separate obligations.
Browser and native runners must use the same shared algorithms; a second math
library or hidden language dispatch in either runner does not satisfy this rule.

## Local and CI checks

Run `npm run check:runtime-policy` to build the current portable archive, test
the gate and reject new observed debt. Run `npm run check:runtime-neutral` for
the strict completion check. The latter intentionally fails while any observed
debt remains. Neither command runs benchmarks or changes stored evidence.

A matching name alone is not a finding. The opcodes `UNARY` and `BUILTIN` select
no rule and are not counted. `REVIEWED` in `check.py` lists the operations on plain
values, such as `zx_binary`, each with a reason and everything its body may call;
a body that calls more counts again everywhere. `LANGUAGE_FUNCTIONS` lists the
engine functions that are one language's library, such as `ZX_BUILTIN_MAP`. Each
counts once until no runner source names it any more. `zx_truth`, JavaScript's
truth rule for untyped values, counts at its definition. `STORAGE` lists fields
that only hold storage, such as a list's parent link.

Names do not show every rule. `operations.txt` gives each operation of the runner, that is
each builtin, method of plain values and instruction, a verdict with its reason: neutral,
shared by several languages, shared with one language's edge cases, or one language's own.
The verdicts are judgements from the specification's descriptions. The check prints their
counts and fails for an operation that has none.

The scanner rejects the retired `ZX_TABLE` value tag and the 17 former engine
operations for tables, metatables, value packs, conversions and tail calls.
It checks their exact C declarations and lowering names in the frontend.
The package manager supplies the host source and header list for each module.
Providers may use private aliases but must not reference retired engine IDs.
These names cannot receive a ledger exemption. A compiled module can implement
the same source-language behavior with ordinary data and functions.

On Linux, run `python3 tests/runtime-neutral/lua_removal.py --build-dir build`
after building `ziran-compile`, `ziran-run`, `zx-core`, `libzx.a`, `zx-modules.so`
and `zx-data.so` together. The legacy binding test exercises the runner with
its current providers, so a stale provider fails the ABI check. A C arithmetic
program verifies that unrelated images link no Lua code. After source deletion,
the core and full runners each execute that image in an empty directory without
tools or an SDK on their search paths. The next probe compiles Lua source through
the compatibility module, deletes the source and repeats those isolated runner
checks with the saved ZX01 image. The runners are copied outside the build
directory, where they cannot load optional libraries beside the SDK runners.
The test checks linked libraries, dynamic symbols and any available local
symbols for Lua and LuaJIT APIs and the optional source compiler entry point.
It inspects the current runtime archive and verifies named errors for a missing
compatibility module and legacy Lua native bindings. This functional boundary
check requires no per-application LLVM compilation.

Both modes inspect `src/numeric_text.h` through the SDK link. Strict mode also
scans `src/ui` and all of `src/platform`, including optional providers for
other operating systems. Review matches in host APIs such as Android JNI
individually. The regular gate includes provider code whenever the runtime
build or an include selects it.

The scanner covers all C/header/instruction and web execution sources, native
and AOT helper/backend roots, Make-expanded core/portable/runner/header lists,
compiler-selected portable dependencies (`-MM`), their local include closure
and global defined/undefined symbols and members of the freshly built archive.
An unresolved required source, failed preprocessor, missing archive or failed
symbol inspection fails the check. Platform-specific source branches also stay
in the conservative source scan. Optional host providers and modules may have
language APIs; those implementations must remain explicitly imported modules,
never unconditional runtime build inputs or hidden runtime dispatch.

`debt.json` contains exact normalized-statement fingerprints with occurrence
counts. It has no directory exemption or wildcard permission. Removal requires
trimming those exact fingerprints in the same reviewed change, so removed debt
cannot silently reappear. A changed/new statement or increased count fails. The explicit
`incomplete` status is mandatory. Do not regenerate this ledger to make a new
violation pass. Review each changed observation against actual semantic removal
and update only the resolved debt. The scanner has no accept/update command.

These checks are conservative signals and dependency evidence, not a proof of
arbitrary C or TypeScript semantics. Names can be erased; static includes do not
resolve computed imports or every platform build; global symbol inspection does
not prove the meaning of anonymous/inlined code. Review changed bodies and
dispatch tables, verify the actual target's dependencies, and run saved-image
and differential behavior checks for each extraction. Do not claim completion
from a clean name search, a baseline, a build or API registration alone.

## Existing semantic inventory

Run `python3 tests/runtime-neutral/update_guards.py` with a fresh compiler,
core and runtime archive. It compares updates and iterator loops on Node, the
core, a native build of the saved image and the web reader. It checks the
operator adapter and tag queries in the image and tests selectors 0 through 37
on both readers. Only 17 is valid. The scalar trace planner leaves `typeof`
and `Number` calls to ordinary execution. Only Boolean conditions enter a
trace. The interpreter still chooses the truth of untyped conditions, and
dense iterator specialization still needs independent review.

Run `python3 tests/runtime-neutral/global_predicates.py` with fresh `ziran-compile`
and `zx-core` binaries. It compares global `isNaN` and `isFinite` with Node on
both saved-image readers, checks that only the consuming image links
`javascript/number-predicates.c` and verifies web rejection of slots 178 and
179. The ZX01 intrinsic fixtures check those holes and their neighbors. The
separate `Number` static methods remain runtime policy.

`object_accessors.py --simple-baseline build/runtime-simple-before.zx` checks
the four legacy Object accessor methods against Node using saved images on the
native core and web reader. Build that baseline from `examples/greetings/main.ts`
before changing the compiler, then build fresh `ziran-compile`, `zx-core` and
`libzx.a`. The simple image must remain byte-identical and omit the Object
adapter. Cases include descriptors, indirect and computed reads, primitive
receivers, inheritance, symbols, conversion order, proxies, abrupt completion
and deleted methods. The adapter owns this policy; the runtime retains strict
property operations and other outstanding object-model debt.

| Area | Current implementation evidence | Required ownership |
| --- | --- | --- |
| Build/link boundary | Lua runtime inputs and linked helpers are removed; `libzx.a` still retains other conversion helpers | Remove policy from unconditional runtime inputs and linked helpers; explicit compatibility imports only |
| Interpreter and values | `src/zx/value.c`, `properties.h`, `reflection.h`, `object_ops.h`, `array_methods.h`, `function_members.h`, `symbols.h`, `iterators.h` implement language coercion, prototype lookup and builtin APIs | JavaScript compatibility module and frontend lowering |
| Instruction metadata/native/AOT | `instructions.def`, `guard_ids.h`, `guarded.h`, `scalar_trace.h`, `trace_batch.h`, `trace_reduce.h`, `trace_llvm.h`, compiler native/LLVM helpers retain language selectors or calls | Neutral typed primitives only; optimization must preserve explicit module calls and effects |
| Python tracing | Python emits explicit compatibility calls for arithmetic, truth, reductions, append, indexing and binding. Readers reject retired selectors `0..16` and `18..36`; selector `17` remains the iterator hint. Automatic numeric/BigInt representation conversion has been removed from trace execution. | Run `python3 tests/zx-image/python-strings.py` with fresh compiler/core binaries to compare saved core, portable and native execution with CPython, including repeated sites, NaN truth, widening, hooks and list identity. Internal bounded numeric trace steps remain shared; JavaScript trace and iterator policy are still outstanding debt. |
| Lua model and execution | `lua_removal.py` checks standalone ZX01 execution on core and full runners, missing compiler dependencies and rejection of legacy native calls. Full application coverage remains open. | The Lua frontend and ordinary linked Ziran functions own language behavior. Shared operations require an independent contract. |
| Browser | `src/platform/web/runtime.ts`, `semantics.ts`, mapping/property/collection/regexp/promise helpers implement JavaScript API and operator policy | Same compatibility implementation and shared C99 cores as native; browser host provider only for host I/O |
| Parents in the browser runner | `src/platform/web/parents.ts`, `own-values.ts` and `methods.ts` keep ZX01's Parents table. They hold no key and no class name; the recorded lines are the browser's own functions to read, set and pass on a parent (`Object.getPrototypeOf`, `Object.setPrototypeOf`, `Reflect.get` and the like) | Goes with the browser runner |
| Other frontends | Conditional frontend identities in runtime/backend dispatch, imports or value coercion in numeric algorithms | Frontend lowering and explicit adapters for Java, C and every other frontend; no silent exemptions |

This is an actionable inventory, not an assertion that every line in these
files is policy. Preserve neutral typed arithmetic and independently useful
mechanisms. Keep current behavioral debt visible until implementation and
saved-image/interoperability evidence support its removal.
