# Implementation status

This reference covers Ziran 0.9.0 and Unreleased work on master. Query the
installed tool with `ziran version`, `ziran features --json` and
`ziran capabilities --json` for its exact contracts and target limits.

## Compilation and execution

Source → ZIR → LIR → optimized LIR → ZX → native (ELF/PE, x86-64/AArch64/ARMv7). WebAssembly lowers from verified ZX through `zx2wasm`. C and Go export from ZIR through `zi2c` and `zi2go`.

The C and Go export backends are kept at parity over the common language
subset: every retained check program that compiles for C compiles for Go and
runs with the same observable behavior, and vice versa. Differences that are
inherent to a target stay declared contracts instead of parity gaps; they are
recorded per target in `ziran capabilities --json` and the feature registry's
`target_support` limits. Today those are CPU `#parallel` regions (threads on
C, serial with a downgrade marker on Go), mutable `TextView` backing bytes
(borrowed on C, snapshotted on Go), and native assembly forms (GNU extended
assembly on C; the checked Go body by default with the cgo and direct ABI
bridges on Go).

`ziran build FILE.zi` defaults to direct native output. Explicit targets are
`--target=c`, `--target=go`, `--target=wasm` and `--target=zx`.
`ziran run FILE.zi` checks and runs the entry. In-process native execution is
the default on Linux x86-64 and on AArch64 and ARMv7 under Linux or Android.
A native lowering failure reports a named gap before initialization.

ZX is revision 30 executable output. `zi2zx --emit lir` exposes the linked
inspection view; `--opt --emit lir` exposes optimized LIR and
`--opt --emit opt-report` reports optimizations. Optimization precedes ZX
emission. `zx2native` consumes decoded and verified ZX; `zx2wasm` emits wasm32.
ZX retains `#asm` templates alongside portable bodies. In-process native
loading selects by usable CPU features. AOT uses the target's baseline ISA and
also supports Windows x86-64 PE. The engine and Wasm use portable bodies and
reject target-only programs before initialization.
Native x86-64 Linux ELF and Windows PE provide `guest_process.Fail` without
a host library: it writes the exact message bytes and a newline to stderr,
then terminates with the requested status.
See [ZX](ZX.md), [ZIR](ZIR.md) and [architecture](ARCHITECTURE.md).

## Source languages

- `.zi` Ziran source is the complete language.
- `.ts` and `.tsx` modules compile through `ts2zi`, which parses and
  type-checks them with Microsoft's pinned TypeScript Go compiler (tsgo) and
  lowers them to ordinary Ziran source, within the
  [native TypeScript subset](NATIVE_TYPESCRIPT.md). Native and browser builds
  use the same path. Explicit `tsconfig.json` projects, import aliases and
  mixed `.zi` modules are supported; classes, unions, async functions and
  JavaScript packages are not yet.
- `zi2ts` exports checked Ziran to strictly typed TypeScript programs and
  libraries; see [Export Ziran to TypeScript](USAGE.md#export-ziran-to-typescript).
- `go2zi` converts a supported Go package into checked Ziran source; see
  [Go source conversion](#go-source-conversion).
- `c2zi` converts a checked C subset into Ziran source with Clang 18 or newer;
  `c2go` and `go2c` chain it with the exporters. See
  [C conversion](USAGE.md#convert-c-source-and-translate-between-c-and-go).

## Go source conversion

Native Go source conversion supports `//go:embed` for string and byte-slice
variables. Go selects and validates the assets; converted programs contain
their bytes and initialize them before ordinary package startup. Byte slices
retain independent mutable storage and empty-slice nilness. `embed.FS` remains
an explicit unsupported boundary pending checked filesystem APIs. Directory
input follows Go's assembly selection rules before rejecting selected native
assembly/object code.

`go2zi` converts a supported Go package into checked Ziran source. The retained
`go_roundtrip` check covers every current `examples/` source and selected Go
fixtures, from both source and saved IR. It compares
formatted Go file inventories and SHA-256 hashes, runs both Go exports with
the same inputs or native tests, and checks conversion stability on a second
cycle. See [the converter guide](USAGE.md#convert-go-source-to-ziran).

Native `sort.Search` bridges checked Go integer predicates to the portable
runtime, retaining closures and bound receivers through allocating callbacks.
The retained case covers call order, nil predicates, nonpositive lengths and
the maximum target integer bound. Defined function types remain a separate
managed representation gap; function-type aliases are covered.

Private procedure and global annotations retain `#scope_file` through source
and saved-IR roundtrips, including C internal linkage and header visibility.
Authored Go array ranges preserve their initial value snapshot when the body
mutates the original array directly or through an alias. Native array
`len`/`cap`, slice length and byte-string length avoid Go-only builtin imports;
array operands preserve constant non-evaluation and once-only call evaluation.
Length-only, nonescaping slice graphs retain the checked borrowed-view library
ABI. Capacity observations or managed storage select one capacity representation
throughout the native graph; unsupported library exports diagnose
`go2zi.managed_export`. Native slices preserve capacity through managed values, checked reslicing,
append/copy/clear and Clip/Grow, with Go 1.27 allocator growth capacities and
portable bounds panics. Zero-size elements and unchecked foreign or mixed
native/generated slice/interface boundaries reject before publication.

Native Go struct descriptors retain each physical field's checked name,
converted payload offset, type, exported/embedded flags, unexported declaring
package path and raw tag bytes in declaration order. Exported fields have an
empty package path. The metadata preserves struct payload layout and existing
field consumers. Native JSONv2 field resolution consumes this metadata without
flattening the physical record layout.

Native Go `encoding/json/v2` and `encoding/json/jsontext` calls use checked
native adapters and `std/go_json_fields`, `std/go_json_text` and
`std/go_json_codec`. Enable these experimental Go packages when loading input:
`GOEXPERIMENT=jsonv2 build/bin/go2zi -entry Main -std std -o OUTPUT INPUT`.
The converted program runs through the native runtime on C, instruction-engine
ZX, native ZX, Wasm and exported Go targets. It does not require a Go JSON
codec at execution time. A caller-owned managed execution remains required;
ordinary library exports keep the `go2zi.managed_export` boundary.

The supported surface includes `Marshal`, `MarshalWrite`, `MarshalEncode`,
`Unmarshal`, `UnmarshalRead`, `UnmarshalDecode`, `JoinOptions`, `Deterministic`,
`AllowInvalidUTF8`, `AllowDuplicateNames`, `WithIndent` and `WithIndentPrefix`.
Options compose left to right, including nil and expanded option slices.
`jsontext.NewEncoder`/`NewDecoder`, `WriteToken`/`WriteValue`,
`ReadToken`/`ReadValue`/`SkipValue`/`PeekKind`, `Value.Kind`, token constants,
`String`/`Bool` token constructors, token `Kind`/`String`/`Bool`/`Clone` and
`Kind.String` use native values. Borrowed string/number tokens are invalidated
by the next decoder operation; `Clone` preserves their contents. Reader and
writer dispatch requires a converted implementation of the exact
`Read`/`Write([]byte) (int, error)` method signature. Readers consume input
incrementally, preserving split UTF-8, escapes and numbers. Writers release
successfully flushed buffers; flush boundaries are not a Go API guarantee.

Codecs cover booleans, strings, checked integer/float values, pointers, arrays,
slices, empty interfaces and maps with checked string keys. Byte slices and
byte arrays use base64; `jsontext.Value` carries raw JSON. Default dynamic
values use bool, string, float64, `[]any` and `map[string]any`. Struct field
resolution consumes checked physical metadata without changing payload
layout: export visibility, declaration order, promoted struct fields,
recursive embedding, shallow-field and explicit-name dominance, ambiguous
field omission, `-`, ordinary names, `omitzero`, `omitempty`, numeric `string`,
`embed` and `case:strict`. Unknown members are skipped under the default
policy. Exact-signature `MarshalJSONTo`, `UnmarshalJSONFrom` and `IsZero`
methods use checked native dispatch, including pointer method sets; a custom
codec must produce or consume exactly one complete value. Byte results,
options, tokens, coders, errors and decoded graphs remain in their managed
execution's traced storage.

Remaining JSON boundaries are explicit:

| Boundary | Current result |
| --- | --- |
| Other options, registries, generic callbacks, coder/token/value methods, JSON function or method values, promoted coder methods and method expressions | Conversion diagnostic. |
| Typed JSON errors and coder internals as JSON values | Unsupported native representation or codec error; semantic/syntax errors currently use ordinary native errors, without Go's typed wrapping, exact text, offsets or error-chain identity. |
| Legacy `MarshalJSON`/`UnmarshalJSON`, text marshaler methods and `errors.ErrUnsupported` custom-codec fallback | Conversion diagnostic; only the checked `To`/`From` custom codec contract above is admitted. |
| Options boxed into another interface, compared against a non-nil option or used as map keys | Conversion diagnostic; concrete Go option identity is not represented. |
| Quoted/control-character tag names, other tag options (`case:ignore`, `format`, `unknown`), duplicate tag options, embedded map/raw expansion and embedded structs with custom codecs | Named native field-resolution error. |
| Named private fields, invalid private tags and allocation through nil private embedded pointers | Named native field-resolution error. |
| Non-string map keys, unsupported Go value kinds, or decoding into a nonempty interface without a concrete custom unmarshaler | Named native codec error. |
| Cycles and codec recursion exceeding 1000 levels | Named native codec error; the depth boundary differs from Go. |
| Continuing after reader/writer or codec errors, exact partial-write state, retry and reset behavior | Unqualified; native coder errors are sticky and invalid I/O byte counts or nil-error short writes fail explicitly. |

General Go conversion boundaries still apply. Full Go standard-library and
tsgo conversion remain unfinished. The retained roundtrip harness compares
supported value/streaming behavior, errors-as-failure, exact token panics,
forced collection, tsgo's JSON wrapper and conversion rejections; it does not
claim parity for the remaining boundaries above.

Native Go dependency records retain private embedded type identity when declarations are renamed. Value, pointer and alias embeddings preserve promoted fields and methods, interface dispatch, recursive type identity and declaring-package metadata across source packages.

Native Go `new(T)` allocates zero-initialized, traced storage using the
checked type layout, including imported private types, aliases, arrays,
slices, maps, interfaces, function values and zero-size values. Pointer-to-array
indexing preserves Go's implicit dereference. Allocations and their layouts
belong to the current managed execution. Go 1.26 `new(value)` evaluates its operand once, then allocates traced
storage initialized with a shallow copy of that checked value. Untyped
constants use their default types; pointer-bearing operands stay rooted
through allocation and copied graphs remain traced. Existing unsupported type representations stay
unsupported.

Native Go pointer dereferences, pointer field selections and implicit value-receiver
adjustments emit Go runtime nil checks. Array and pointer-to-array indexing emit
Go nil and bounds panics, including addresses used by stores. Single assignments
stage operands and right-hand values before the final store check; nil pointer
receiver methods remain callable. Constant array `len`/`cap` and index-only range
retain Go's non-evaluation rules. Method-expression and interface value-method
wrappers preserve their checked receiver type and package path in the panic.
Go compiler devirtualization can change panic text; converted wrappers follow
the dynamic wrapper semantics. Ordinary borrowed exports retain their ABI;
checks use the shared panic context when the program already requires one.
These checks belong to converted Go; ordinary Ziran keeps its manual-safety default.

Native Go procedures and concrete methods support named result variables,
including zero initialization, bare/explicit returns, tuple forwarding,
blank results and traced captured/addressed result cells. Single-result
closures share the same storage semantics. Named results with defer and
named results in generated Go remain unsupported; general multiple-result
function values remain outside the checked invocation ABI.

Single-threaded `sync.Once.Do` and `sync.OnceValue` preserve one-time execution,
zero-state copies and traced cached identities through the portable runtime.
Initializer panics retain Go 1.27's `[recovered, repanicked]` annotation
through the same portable panic printer on every target.
Panic printing state is owned by `GoContext`: runtime checks and callbacks
inside `Error`/`String` use the same fatal printing path as explicit nested
source panics, preserving runtime panic type names and bypassing the OnceValue
repanic annotation for fatal failures. Native goroutines, threaded shared
executions and observable panic recovery remain unsupported.

Channel state still requires a representable checked binding.
Builtin `print`/`println` reject with `go2zi.builtin_print`: Go runtime
stderr formatting, spacing and runtime-specific value formats do not yet have
an exact native Ziran implementation.

Canonical typed-pointer casts and staged constant pointer indices retain native
argument-vector byte access and null sentinels. General unsafe operations still
require their complete checked lowering. Authored empty, sparse and keyed array
literals preserve zero-filled omissions and source-ordered evaluation, including
named arrays, nested arrays, package globals and zero-length fixed arrays.
Checked vector pushes through stable local and parameter pointers preserve
receiver identity and pushed-value evaluation order. The Base64 source and
saved-IR spec retains exact Go output and behavior through these operations.
Generated reserve, resize and bounded resize closures recover their checked
vector operation only when the recovery, size bounds, growth, copy, owned-drop
and count-commit steps all match. Pushes through indexed vector receivers are
recovered when the pushed value is effect-free and cannot panic. Native `New`
is recovered for scalars and module-local plain records. Vector growth,
appends, swaps, clears and frees through a stable pointer receiver or one of
its fields keep their receiver identity; the arena, context and hexadecimal
decoding specs retain exact Go output and behavior through these operations
and through partial record literals with owned fields.

C export orders record definitions through fixed-array element dependencies.
Fixed arrays of slices retain their native slice-record layout in fields, locals
and globals. The retained exporter check exercises these layouts from source
and saved IR.

The covered subset includes the portable examples, selected native entry
wrappers and named exports, native methods, multiple results and variadic
native bindings, native nil versus empty slices, callback binding and retained
captures, native field access, foreign types, the standard Go channel-selection wrappers, and a
marked CPU `#parallel` region exported from saved IR. Computed slice bounds
and mixed-case enum members preserve their exported Go forms. Checked
float-to-integer casts, variable shifts, conditional expressions and staged
short-circuit calls also have retained source and saved-IR roundtrip coverage.
The inverse checks generated numeric helpers by body, signature and builtin
bindings before reconstructing their checked Ziran operations. Generated map
operations preserve nil initialization, shared storage, comma-ok results,
membership, key snapshots and cross-module record identities. Deferred native
calls preserve captured arguments, reverse cleanup order and panic cleanup.
Open imports are qualified when recovered declarations would shadow one another.
Generated `Result(T, E)` records recover their typed generic uses and erased
owner module; binary decoding and the square-root corpus retain exact Go output.
Named loop exits and continues recover their source loop bindings, including
named while conditions with staged short-circuit calls, collection loops and
computed inclusive range bounds. Constant bounds retain their checked integer type.
The range inverse preserves the final-value overflow guard and the step before
each continue, including a terminating continue with no emitted footer.
Retained source and saved-IR checks exercise nested loops and signed-limit bounds.
Staged arithmetic compound assignments recover their old-value and RHS captures,
including destinations captured by address, while retaining alias mutation order.
Scalar defaults and integer tokens in floating-point contexts retain their Go
forms. Retained source and saved-IR checks exercise recursive address updates
and shared-module scalar operations.
Consecutive call captures recover leading arguments in their original order;
earlier variable reads, evaluated receivers and potentially panicking argument
operations prevent that substitution. Recursive negated returns and negative
literal range bounds also retain their exported forms.
Captured collection loops recover their bounded array views, count and cursor
as one checked loop. Complete array and record constructions recover returned
literals and array-valued record fields without adding address captures.
Typed bitwise and arithmetic uses identify erased `enum_flags` declarations;
redundant enum conversions retain the checked enum context. Staged callback
and record-field conditions recover short-circuit evaluation order, while
typed local declarations retain the context of floating-point conditional arms.
Computed ranges recognize generated unused guards and retain explicit constant
bound types so nested loops keep their exported staging.
Ordered scalar captures reconstruct indexed comparisons only when their reads,
calls and possible panics retain the same order. Captured string slices keep
their base before effectful bounds, and indexed mutations preserve the index,
destination, old value and RHS captures, including numeric conversions.
Unaliased scalar locals can retain their original short-circuit expressions;
reads through aliases and operations that may panic stay ordered.
Repeated scalar constant tables retain interning and signed zero through a
validated helper. Empty array views reuse persistent zero-length storage.
The inverse distinguishes generated unused-variable guards from explicit
source discards, preserving the Go target's discarded deallocation operations.
Pointer dereferences use postfix source syntax so field access and indirect
procedure calls retain their binding. Recognized generated startup guards
recover simple global initializer assignments and shared module dependencies,
including one-time execution. The inverse validates state transitions, panic
checks, dependency order, wrapper signatures and initializer identities before
removing startup code. Go initialization belongs to import roots, including
roots with no initializer of their own; imported modules start through their
parent's ordered guard. A compact startup-import graph in the Go output
preserves aliased and unused initialization dependencies for the inverse.
The inverse validates the graph against guard calls and wrapper ownership;
cyclic root components retain one owner and the runtime cycle guard.
More complex initializer bodies or erased declaration
identities still require checked recovery data; changed guards are rejected
without publishing partial output.
Generated `host_api` interfaces recover ordinary foreign declarations only
when the complete interface, storage, setter and every storage use match the
exporter-owned bridge. Host method values, escaped interfaces and extra writes
are rejected. Retained source and saved-IR checks execute string and process
bridges, wide numeric and opaque-pointer payloads, and recursive array views
with host writes and cycles. Erased `*void` pointers retain their generated
`*byte` spelling; reserved record-field names keep their exported Go spelling.
Checked `Vec(T)` specializations recover their template owner, indexed reads,
bounded views, push/clone/pop/get operations and owned text builders. The inverse
validates complete allocation-recovery branches, overflow guards, growth policy,
copy bounds and resolved builtin identities before reconstructing mutations;
short-circuit branches keep those mutations conditional. Complete recursive
move and cleanup sequences restore ownership through nested vectors, records
and fixed arrays. Cleanup guards must have no other uses; drop loops must cover
every owned child in order. Retained source and saved-IR cases execute moves,
swaps, clear/free, empty and nonempty options, clones, returned/discarded values,
and text builders. Altered growth, partial drops, escaped guards and incomplete
builder finishes are rejected without publishing output. Dynamic receiver
staging, other allocation primitives and native pointer/ABI profiles still need
their complete checked inverses.
Canonical generated `TextView` patterns recover borrowed byte views and owned
`Text` views. Recovery validates unsafe symbol identities, matching byte lengths
and complete descriptor captures, retaining their order across calls and
conditional branches. Source and saved-IR roundtrips cover UTF-8 replacement and
validation, binary field decoding, path cleaning and owned text formatting.
The converter recovers native aliases and adapters where the Go output identifies their
shape. General escaping closures, direct Go channel/select
operations, arbitrary native map writes, several native interop shapes and
arbitrary Go generics still need checked inverses. Native assembly files, cgo and
other unsafe operations still require checked inverses. Coverage varies with the selected
build profile. Source formatting, ordinary comments, inactive variants and
information erased by the exporter are outside source-fidelity coverage.

The common target contracts above still apply. A serial Go loop can have lost
its original CPU `#parallel` declaration, and Go's `TextView` snapshot can
have lost the C borrow intent. Reconstructing the native assembly or cgo
callback profiles requires original checked ABI metadata and preservation of
cgo pointer checks. For the recognized entry and import adapters, `zi2go`
regenerates the files it owns from the reconstructed modules.

## Planned target state

Not shipped. These are the roadmap targets described in
[target architecture](ARCHITECTURE.md#target-architecture-roadmap); the
sections above remain the current contract.

- `ts2zi` with full TypeScript semantics: a complete TypeScript project
  becomes checked Ziran source, built into `.zx`, native or Wasm output by the
  ordinary toolchain. See the [TypeScript roadmap](NATIVE_TYPESCRIPT.md#roadmap-full-typescript-projects).
- `go2zi` for complete Go, including the standard library converted from
  source, so tsgo itself converts into Ziran. Code converted from Go keeps
  Go's garbage-collected semantics through a precise tracing collector;
  native Ziran keeps manual memory management.
- The round-trip gate for every converter pair: pass-1 semantic
  equivalence, a pass-2 fixpoint reproducing the source and IR exactly, and
  bit-identical IR across repeated runs. It runs today in `go_roundtrip` for
  every Go case and in `c_roundtrip` for the C fixtures marked `fixpoint`.
  The `zi2ts`/`ts2zi` pair covers scalars, value records, fixed arrays and
  native-width integers with checked shifts, and native callback arguments,
  results and aggregate fields, including nested signatures. The remaining C
  fixtures and general TypeScript runtime still need the full gate.
  Authored `try` statements also preserve division and remainder zero-divisor
  `RangeError` completions across modules and native callbacks, including
  `finally` overrides and error roots that survive collection.

## Language and library reference

The checker supports procedures, records, enums, generic specialization,
imports, fixed arrays, slices, vectors, compile-time execution, laws and
explicit foreign bindings within the contracts reported by `ziran features`.
A checked program can still use operations unavailable on its selected target;
check the actual target before distributing it.

- [Language reference](LANGUAGE_DIRECTION.md)
- [Compiler and standard library guide](USAGE.md)
- [Owned values](OWNED_VALUES.md)
- [Laws and proofs](LAWS.md)
- [Unicode](UNICODE.md)
- [Packages](PACKAGES.md)
- [Feature registry](FEATURES.md)
- [Authoring workflow](AUTHORING.md)

## Runtime safety

Safety is manual by default. `--checks` opts into build-wide runtime checks;
`#checks` retains bounds checks in selected regions. The instruction engine
always checks. Generated Go also has its own runtime checks. These mechanisms
have different coverage; see [checks](USAGE.md#checks).

## Learning

Native builds record a local corpus by default. `ziran learn off` disables
recording; `ZIRAN_LEARN=off` overrides it for a command. Benchmarks run with
learning off. C-teacher verification and policy training are offline commands;
normal builds use the checked-in policy table. See [learning](ZX.md#learning).
