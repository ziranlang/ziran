# Ziran architecture

Ziran owns the language, compiler, standard library and executable runtime.
Applications own product code; Kryon owns UI widgets and rendering.

The sections below describe the shipped compiler. Where the toolchain is
headed, with whole TypeScript projects as the flagship milestone, is in
[target architecture](#target-architecture-roadmap).

## Compiler pipeline

Source → ZIR → LIR → optimized LIR → ZX → native (ELF/PE, x86-64/AArch64/ARMv7). WebAssembly lowers from verified ZX through `zx2wasm`. C and Go export from ZIR through `zi2c` and `zi2go`.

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

C and Go exporters consume the same checked [ZIR](ZIR.md) model. All routes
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

## Target architecture (roadmap)

This section is the intended end state, not a description of shipped
behavior. [Implementation status](IMPLEMENTATION_STATUS.md) and the sections
above describe what works today; [open work](../plans/open-work.md) tracks the
steps in between.

Ziran source is the hub. Every syntax frontend produces ordinary Ziran
source, every program passes the same parser, checker, borrow checker and
diagnostics, and every backend consumes the one checked IR that results:

```text
TypeScript project ─ ts2zi ─┐
Go package ───────── go2zi ─┤                      ┌─► .zx ─► native, Wasm
C sources ────────── c2zi ──┼─► Ziran ─► checked ──┼─► zi2c ─► C
Ziran source ───────────────┘   source     ZIR     ├─► zi2go ─► Go
                                                   └─► zi2ts ─► TypeScript
```

No frontend approves a program on its own. A foreign checker resolves names
and types in its own language; the Ziran front end then checks types,
ownership, borrows and target support, and reports diagnostics at the
authored source location.

### Flagship milestone: TypeScript projects to `.zx`

A complete TypeScript project, with its `tsconfig.json`, many modules and
packages, becomes a first-class Ziran input. `ts2zi` uses tsgo, Microsoft's
native Go port of the TypeScript compiler, to parse the project and resolve
its types, then writes editable Ziran modules. The ordinary toolchain builds
those modules into `.zx` bundles, native executables or Wasm, and the
generated Ziran source stays beside the output for review, editing and
diffing. The same project can therefore be developed with TypeScript editor
tooling and shipped as checked native code. Detail:
[native TypeScript roadmap](NATIVE_TYPESCRIPT.md#roadmap-full-typescript-projects).

Like `go2zi`, `ts2zi` is a standalone tool, so Ziran's C bootstrap still
builds without a Go or JavaScript toolchain. Over time it replaces the direct
`.ts`/`.tsx` frontend that builds common IR today.

### Converter pairs and the round-trip gate

Converters come in pairs that close a loop through Ziran source: `zi2go` with
`go2zi`, `zi2c` with `c2zi`, and `zi2ts` with `ts2zi`. A pair is accepted for a
program only when all three assertions hold:

1. **Semantic equivalence (pass 1).** Exporting Ziran to the other language
   and converting it back yields IR with the same observable behavior as the
   original IR.
2. **Fixpoint (pass 2).** A second export and conversion reproduces the
   first-pass source byte for byte and the first-pass IR one to one.
3. **Determinism.** Repeated runs on the same inputs and toolchain produce
   bit-identical IR, including after optimization.

Programs that pass in both directions form the verified common subset. Within
that subset a program can move between Go, C, TypeScript and Ziran without
changing behavior: the guarantee is a complete swap within the verified
common subset, not a translation of arbitrary Go, C or TypeScript. Anything
outside the subset stops with a named diagnostic and publishes no output.

### Status of each route

| Route | Today | Target |
| --- | --- | --- |
| `zi2c`, `zi2go` | Shipped exporters from checked ZIR. | Unchanged. |
| `go2zi` | Shipped for a [checked subset](IMPLEMENTATION_STATUS.md#go-source-conversion). | Round-trip gate with `zi2go`. |
| `c2zi`, `c2go`, `go2c` | Shipped for a checked C subset. | Round-trip gate with `zi2c`. |
| `.ts`, `.tsx` | Native subset, built directly into common IR. | Replaced by `ts2zi`. |
| `ts2zi` | Not implemented. | Whole TypeScript projects to Ziran source. |
| `zi2ts` | Not implemented. | TypeScript from checked ZIR. |

Today's `c_roundtrip` and `go_roundtrip` checks run the original and converted
programs on the same inputs and compare their output; `go_roundtrip` also
compares formatted Go file hashes and repeated conversion stability. The
target gate applies all three assertions at the IR level to every pair.
