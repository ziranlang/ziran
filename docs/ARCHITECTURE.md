# Ziran architecture

Ziran owns the language, compiler, standard library and executable runtime.
Applications own product code; Kryon owns UI widgets and rendering.

The sections below describe the shipped compiler. Where the toolchain is
maintained is described in [current maintenance scope](#current-maintenance-scope).

## Compiler pipeline

Implementation files live under `cmd/compiler/`, grouped by phase, output
language and CPU target. The [compiler structure and efficiency analysis](../plans/2026-12-04-compiler-structure.md)
maps those folders and identifies the remaining sharing opportunities.

Source → ZIR → LIR → optimized LIR → ZX → native (ELF/PE, x86-64/AArch64/ARMv7). WebAssembly lowers from verified ZX through `zx2wasm`. C and Go export from checked ZIR through `zi2c` and `zi2go`.

The frontend checks imports, types, expressions, laws and ownership rules before
writing `.zir`. The linker includes reachable code, lowers to LIR, verifies and
optimizes it, and writes verified ZX instructions. The native backend consumes
those instructions and applies CPU lowering and platform ABI services.
`ziran build FILE.zi` selects native output by default. `zx2native --emit elf`
writes ELF on Linux and PE32+ on Windows; supported CPU/platform combinations
and service limits are diagnosed by the selected backend.

Checked procedure specializations carry ordered assembly templates alongside
portable LIR. The verifier checks their bindings against the common signature.
The native loader chooses an eligible template during compilation and keys the
compiled-code cache by executable identity and usable target features. When
no optional template matches, the same backend compiles the portable LIR.
A target-only procedure requires a matching native target before initialization.

In-process native execution is the default on Linux x86-64 and on AArch64 and
ARMv7 under Linux or Android. Use `zi2zx run --backend engine` to select the instruction
engine explicitly. A failed native lowering stops at preflight. Browser
execution uses the Wasm tier. See [ZX](ZX.md).

Native instances retain globals, heap and checked pointer slots between calls.
Temporary frame storage lives only during an active outermost invocation,
including its reentrant host callbacks, and is released on return or trap.
Idle instances do not reserve the frame limit, keeping multiple bundles usable
in a 32-bit address space. The full limit and pointer lifetime checks still
apply during execution.

## Safety and capabilities

Safety is manual by default. `--checks` enables build-wide runtime checking;
`#checks` retains bounds checks for a selected region. The instruction engine
always checks. See [the guide](USAGE.md#checks).

Host capabilities describe typed services required by linked code. Host
bindings implement them; CPU instruction lowering and ABI veneers implement
the machine target. A missing binding or unsupported instruction is an error.
Programs without graphical imports run without a graphical host.

## Shared checked representation

The C and Go exporters consume the same checked [ZIR](ZIR.md) model. All routes
must preserve observable language behavior within their supported subset.
Contexts own parsed declarations, interned text, source spans and scratch
storage. Linked programs retain contexts whose data they borrow. See
[compiler embedding](COMPILER_API.md) for lifetime and concurrency rules.

`go2zi` is a standalone Go source converter. It uses the Go parser and type
checker for one package, recognizes selected `zi2go` lowering patterns, and
emits editable Ziran modules and an entry and source inventory. It publishes
the output after `ziran check` succeeds. Keeping this path outside the compiler
frontend lets Ziran's C bootstrap build without a Go toolchain.

The Go exporter attaches `// #scope_file` to private procedures and globals.
The inverse restores that declaration's scope and then restores exported scope,
so a Go roundtrip retains native C internal linkage and header visibility.
Authored Go array ranges copy their operand once before entering a Ziran
collection loop. Array `len`/`cap` use Go's checked constant-evaluation rules;
nonconstant operands are evaluated once through a typed helper. Slice and
string lengths use their native counted views.

Complete generated typed-pointer conversions recover their native casts.
Pointer indexing recognizes the exporter's staged `unsafe.Slice` bounds, and
constant index staging stays within its block and short-circuit boundary.
Sparse or keyed authored array literals pass their explicit values, in source
order, to a typed helper that places them in a zero-initialized fixed array.
Checked vector pushes also recover an explicit dereference of a stable local
or parameter pointer. Object-based assignment and address-use analysis excludes
reassigned pointers, closure writes, escaped pointer identities and fields.

The C exporter orders record definitions by their by-value dependencies,
including fixed-array elements, while retaining the checked IR's type inventory.
Fixed arrays of slices use native slice records as their element type in fields,
local storage and globals.

## Current maintenance scope

Ziran is being reduced to the capabilities used by Shovey, Inner Breeze,
Terminal and Jungle, including their shared packages and shipped platforms.
The reduced architecture is native Ziran through the shared checked IR into C
hosts and ZX application packages. Existing TSX screens and Kryon adapters
keep their frontend until app migrations remove those callers.

The pinned tsgo bridge remains temporarily necessary for authored TSX. Completing general
Go conversion, translating tsgo into Ziran, full TypeScript/JavaScript semantics
and universal converter round trips are outside the maintenance goal. Existing
converter code remains until its build and test consumers can be removed
coherently; its presence is not a new development objective.

See [implementation status](IMPLEMENTATION_STATUS.md) for existing behavior and
[the reduction plan](../plans/four-app-reduction.md) for app dependencies,
removal order and acceptance gates. Retain the native execution, verification,
foreign ABI and application data contracts those apps actually use.
