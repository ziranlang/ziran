# Compiler structure and efficiency

The layout baseline on 2026-12-04 had 222 maintained Ziran files and 205,025
physical lines. This count includes comments and blanks; it excludes tests,
generated bootstrap C, runtime C, tools outside `cmd/compiler`, and the
standard library. Moving the files changed navigation, not that count or
compiler speed. The implementation and remaining work below concern sharing.

## Source map

All former `cmd/compiler_*.zi` files live under `cmd/compiler/`:

```text
cmd/
├── zi2c.zi, zi2go.zi, zi2ts.zi, zi2zx.zi, ...  command entry points
├── c2zi/, go2zi/, ts2zi/                      source converters
└── compiler/                                 files    lines
    ├── check/                                   13   25,832
    ├── frontend/                                23   25,778
    ├── targets/                                 16   19,516
    │   ├── x86_64/
    │   ├── aarch64/
    │   ├── armv7/
    │   └── arm/                         shared ARM byte writer
    ├── ir/                                      10   19,442
    ├── c/                                       14   18,599
    ├── machine/                                 21   15,957
    ├── runtime/                                 13   14,024
    ├── semantic/                                39    9,227
    ├── ts/                                       7    8,151
    ├── go/                                       4    7,755
    ├── loader/                                   8    6,299
    ├── opt/                                     12    6,054
    ├── host/                                     8    5,136
    ├── wasm/                                     7    4,756
    ├── link/                                     6    4,707
    ├── support/                                  3    4,509
    ├── laws/                                     4    3,554
    ├── tools/                                    5    2,228
    ├── cache/                                    2    1,676
    ├── objects/                                  2    1,521
    └── learning/                                 5      304
```

`ts/` holds TypeScript export and request integration; the separate `ts2zi/`
tool owns conversion. `semantic/` owns authored-language elaboration;
`check/` owns checked types, calls, effects and borrows. `frontend/` parses
and builds checked-source records. `runtime/` owns the instruction engine
and executable instances; `host/` bridges compiler and operating-system
services. `objects/` contains the current x86-64 ELF and PE container writers;
ARM headers and instruction relocations remain beside their targets; common
container planning and initialization live in `objects/image_layout.zi`.

Explicit relative file imports make dependencies visible. Basenames retain
family names such as `ts_source.zi` and `c_emit.zi`, because module identities
and generated native symbols share a tool graph. `source_text`,
`compilation_context`, `semantic_edit`, and `zx_bundle` avoid collisions with
the existing standard modules and command entries; `program_link` avoids the
system C `link.h`; `syntax_parser` keeps generated private symbols distinct
from runtime `parse_*` functions; `ir_serial` avoids the handwritten runtime
`zir_serial.h`. Generated bootstrap root
directory IDs remain stable; their actual C/header filenames use the new
module names.

## The shared lowering already exists

```text
source → checked ZIR ────────────────────→ C / Go / TypeScript source
              │
              └→ LIR → optimization → verified ZX
                                          ├→ Wasm
                                          ├→ instruction engine
                                          └→ machine IR → register allocation
                                                            ├→ x86-64 encoder
                                                            ├→ AArch64 encoder
                                                            └→ ARMv7 encoder
```

[`machine_pipeline.zi`](../cmd/compiler/machine/machine_pipeline.zi) calls
the shared `MachineLower` and `RegAllocAllocate` before choosing an encoder.
[`abi.zi`](../cmd/compiler/machine/abi.zi) owns register and calling-convention
facts; [`machine_ir.zi`](../cmd/compiler/machine/machine_ir.zi) represents
operands, calls, copies, frames and relocations. Optimization, liveness and
allocation do not need a separate implementation for each CPU.

Go follows the same broad design: shared SSA optimizations, architecture
lowering and allocation, then assembly generation. Its compiler documents
describe both the [overall pipeline](https://go.dev/src/cmd/compile/README)
and [SSA lowering](https://go.dev/src/cmd/compile/internal/ssa/README).
For Ziran, the useful change is to finish sharing the existing machine layer.
Another assembly IR alone would add another representation to maintain.

CPU instruction bytes, immediate ranges, branch reach, register constraints,
32-bit value pairs, relocations and platform ABI veneers still need explicit
target implementations. Source exporters also need checked types, names,
ownership and source locations that machine IR has already lowered away.

## What 80% would mean

An 80% compiler-source reduction would leave 41,005 lines and remove 164,020.
All `targets/` code is only 9.5% of the compiler. Even counting the entire
shared `machine/` and `objects/` folders gives 36,994 lines, or 18.0%. Those
folders cannot account for an 80% whole-compiler reduction, and most of their
code implements necessary behavior rather than duplication.

A scan of exact cross-file 12-line windows covers 2,864 source lines, about
1.4% of the compiler. Method: trim whitespace, omit blank lines, line comments
and import lines, and retain windows containing at least 240 characters.
Count each covered line once per file. This is an indicator of obvious
sharing candidates, not a net deletion estimate: one implementation must
remain, and equivalent algorithms with different spellings are not counted.
The strongest pair is the x86-64/AArch64 encoder pair, covering 513 matching
lines per side; AArch64/ARMv7 covers 470. The two ARM ELF writers share 122.

An 80% reduction in compile time means a fivefold speedup. Even eliminating
one phase entirely cannot achieve that unless it consumes at least 80% of
the original time. Source-line reduction and compilation speed therefore
need separate baselines. No timing improvement is claimed for this layout
change. Existing turnaround results and remaining profiling work are tracked
in [open work](open-work.md#compiler-and-tools).

## Shared native image construction

The three native encoders now use one concrete `machine/image_build.zi`
implementation for section planning, global initialization, runtime headers,
source-relocation lookup and image validation. Target adapters retain their
existing relocation enums and field widths. This replaces three generated
copies of the section builder; the small ARM adapter remains specialized for
each encoder owner.

The native and target-neutral views borrow one code buffer from the enclosing
encoder owner. Instruction ranges are measured in their final record format;
the writing pass must reproduce them before their vector is transferred to
the output. Block offsets and function entry offsets are also transferred.
Image relocation conversion reuses the encoder's existing one-source-per-
instruction lookup instead of allocating another linked index. Cached images
still own their code bytes independently.

For nonempty tables this removes up to seven allocations per encoding. With
`C` code bytes, `F` functions, `B` blocks, `I` instructions and `R` source
relocations, the eliminated duplicate logical storage is
`C + 8F + 8B + 20I + 4R` bytes. This counts payload, excluding allocator
metadata and spare capacity; it is not a measured peak-RSS reduction. Code
storage itself goes from two buffers to one. No compiler-wide timing or 80%
speedup is established by this change.

The affected compiler sources total 10,853 physical lines including the new
shared module, down from 10,957: a net reduction of 104 maintained lines.
The main benefit is less allocation, copying and generated duplication.

Verification and measurement still precede output replacement; both passes,
offset/count agreement, target checks and final image validation remain.
Complete native-owner exchanges move the borrowed code views with their
buffers, and failures release transferred layout storage with the output.

## Native container layout

The ELF and PE containers borrow the encoder's canonical global/constant
offset tables. Previously, every global and every global-address relocation
walked the globals' prefix again. Shared section validation remains linear,
while each subsequent global-address lookup is constant time. Global/address
work changes from `O(G² + G*R)` to `O(G + R)` for `G` globals and `R` global
relocation fields; this excludes other container work and output-byte writing.

The ARM ELF writers consume `MachineImage` directly, including its function
offsets. The pipeline no longer allocates and fills a target-specific
function-extents vector: one allocation and `24F` logical payload bytes are
removed per ARM executable with `F` functions. No replacement lookup storage
is allocated. The borrowed views move with the existing encoder owner.

The affected compiler sources have 209 fewer physical lines, including the
new shared module. Temporary before/after probes produced 80 ARM ELF and
16 x86-64 ELF/PE images with identical bytes; the eight Linux x86-64 cases
also returned the expected result. ARM probes cover mixed global alignments,
initializers, runtime state, pointer tables and rejected relocations.

`objects/image_layout.zi` owns section-offset validation and global initializer
writing for all three CPUs, plus the static ARM needs, runtime-state layout
and pointer-table initialization. Target writers retain their startup code,
instruction fields, runtime emission and ELF32/ELF64/PE headers. Each target's
section validation order and limits remain explicit. These algorithmic and
allocation changes do not establish a compiler-wide timing percentage.

## Remaining feature-preserving work, in priority order

| Area | Evidence and proposed boundary | Acceptance |
| --- | --- | --- |
| Encoder lifecycle | The shared section builder and layout transfers are implemented. `x86_64.zi`, `aarch64.zi` and `armv7.zi` still repeat output publication and measure/write orchestration. Share the remaining lifecycle only where target-specific state and failure ownership remain explicit. | Identical deterministic images, error locations, size limits and failed-output ownership behavior on all three targets. Measure net source reduction after paying for shared helpers. |
| Image planning | Canonical function/global offsets, section validation, global initializers and static ARM data/fuel/trap state are shared. Remaining common segment/text planning may move behind explicit ELF32/ELF64 header writers and target startup/relocation hooks where it removes net duplication. `x86_image.zi` retains its dynamic linking, archives and host policy. | Preserve page alignment, permissions, zero fill, initialization order and relocation overflow rejection. Keep current dynamic linking and foreign-call support where implemented. |
| Instruction descriptions | Width/sign/opcode decisions recur in the target encoders and inline-assembly validation. Use shared descriptors for operand roles, legal widths and effects, with per-target encoding forms. Extend the current `MachineOpcode`, ABI and SIMD metadata instead of creating another semantics model. | Existing encoder and malformed-input cases remain equivalent; measure generated tables as well as handwritten source and build cost. Keep allocator and post-allocation verifier independent. |
| Checked source export | C has separate expression/statement emitters, while `go_backend.zi` and `ts_source.zi` own large traversals. `portable_body.zi` already shares some body handling. Extend it for control-flow walking and checked evaluation order; keep language-specific type spelling, integer rules, exceptions and runtime operations in their respective folders. | Existing C/Go/TS execution, source maps and supported roundtrip fixed points retain their behavior. Do not route source exporters through machine IR or erase language-specific semantics. |
| Frontend and cache work | The two largest folders are parsing and checking. Profile repeated parsing, canonical-path work, name lookup, hashing and cache restoration separately for cold and warm conversions. Reuse context-owned results only while their source, options and lookup generation remain valid. | Same diagnostics, compile-time execution, invalidation and full-conversion output; measure wall time, CPU time and peak memory on Alpha before and after each change. |

Continue from the shared image builder and measured-layout ownership boundary.
An 80% reduction may be a useful target for repeated scaffolding; it is not
an estimate for the whole compiler. Each extraction must demonstrate its own
net reduction and behavior equivalence before the next one starts.

Every implementation batch must run all retained `make check` cases and the
bootstrap fixed-point proof, including refreshed seeds when compiler output
changes. Cross-target executable validation uses the retained target/emulator
and device coverage; compilation alone does not prove execution on a CPU.
Performance comparisons run on Alpha's physical host with matched cold/warm
inputs, target features and options, retaining raw samples and applying the
repository's symmetric outlier policy. An unavailable Alpha leaves performance
claims unresolved; it does not justify measuring on a different host.
