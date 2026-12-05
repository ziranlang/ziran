# Compiler structure and efficiency

`cmd/compiler/` has 251 maintained Ziran files and 205,855 physical lines.
This count includes comments and blanks; it excludes tests, generated bootstrap
C, runtime C, command entry points outside `cmd/compiler`, and the standard
library. The implementation and remaining work below concern sharing.

## Source map

All former `cmd/compiler_*.zi` files live under `cmd/compiler/`:

```text
cmd/
├── zi2c.zi, zi2go.zi, zi2ts.zi, zi2zx.zi, ...  command entry points
├── c2zi/, go2zi/, ts2zi/                      source converters
└── compiler/                                 files    lines
    ├── check/                                  13    26,023
    ├── frontend/                               26    26,128
    ├── targets/                                16    18,246
    │   ├── x86_64/
    │   ├── aarch64/
    │   ├── armv7/
    │   └── arm/                         shared ARM byte writer
    ├── ir/                                     10    19,586
    ├── c/                                      14    18,347
    ├── machine/                                22    16,131
    ├── runtime/                                13    14,021
    ├── semantic/                               60    13,404
    ├── ts/                                      7     8,665
    ├── go/                                      4     7,732
    ├── loader/                                  8     6,256
    ├── opt/                                    12     6,054
    ├── host/                                    9     5,362
    ├── wasm/                                    7     4,754
    ├── link/                                    6     4,638
    ├── support/                                 5     1,003
    ├── laws/                                    4     3,511
    ├── tools/                                   5     2,207
    ├── cache/                                   2     1,670
    ├── objects/                                 3     1,813
    └── learning/                                5       304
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

`host/foreign.zi` owns common primitive C and compiler-runtime bindings.
`host/foreign_ir.zi` adds bindings to canonical frontend IR types without
adding the frontend to the instruction engine. Bindings involving private
parser or checker records, or differing signatures, remain beside their consumers.
Generated C declarations share the platform-specific symbol prefix through
`ZIRAN_ASM_SYMBOL`; runtime include analysis retains its header when needed.

`support/fixed_array.zi` replaces 159 repeated private fixed-storage wrappers
with `FixedArray(Element, Count)`. Record fields retain their element types,
capacities and by-value ownership. Type applications compare type arguments
by declaration identity and value arguments by their checked canonical value.
The C exporter consumes checked foreign parameter/result types directly,
instead of reparsing the authored signature after those types were resolved.

This storage consolidation removed 607 net maintained compiler lines. Temporary source and
saved-IR probes run 36 C/C++ executables and reject eight mismatched value,
capacity or nominal-type cases; all nine generated C/header pairs match.
The 209 retained records across the nine former wrapper owners preserve their
sizes, alignments and all 1,024 field offsets. Deleted wrapper declarations
are excluded from that retained-record count.

Together with the accompanying Go callback correction, compiler source fell
from 206,522 to 206,012 physical lines. Listed generated bootstrap C/header
output grew from 416,923 to 418,600 lines; generic storage applications retain
concrete records in consumer headers. This batch reduces maintained source;
generated-output size and compilation speed need separate measurements.

The complete retained suite passes all 272 cases, with no reused results.
All 97 regenerated bootstrap roots reproduce themselves at the next stage.
The independent `make check-bootstrap` proof also passes.

## Shared quoted-text scanning

`support/source_text.zi` owns quoted-literal boundaries, matching parentheses
and searches outside quotes. Source headers, record value applications,
`type_of`, field directives and parameter literal classification reuse those
rules. Strict callers still reject unfinished literals; bounded scans retain
their end-of-input behavior. Record-field iteration keeps its existing bounded
scan, without measuring the whole record for each field.

This consolidation removes 73 net maintained compiler lines, from 206,012 to
205,939. Quoted `)` and `(` bytes no longer end or extend a generic application,
and a `#` inside a quoted field type no longer starts a field directive.
Temporary probes run 42 C, Go and native ZX executions, compare 21 byte-identical
source/saved output pairs and reject four distinct quoted-value identities.
Direct field/type error probes and the unchanged source-scanner fingerprint
also pass on C, Go and the portable engine.

Listed bootstrap C/header output grows from 418,600 to 418,702 physical lines;
this is a maintained-source reduction, without a generated-size or speed claim.
Bootstrap generation now removes unlisted dependency copies before its retained
checks and stage-2 proof, matching the exact file layout that gets published.
Standalone seed consumers declare their shared header provider paths explicitly.
All 272 retained cases execute without reused results; the update and independent
bootstrap proofs both pass for all 97 roots in that exact layout.

## Shared native encoder operands and traversal

`machine/encode.zi` owns typed physical-register validation, aggregate
construction in member order, and the ARM function/block/instruction walk.
Target adapters retain their scalar/float-width predicates, allowed registers,
stack addressing, memory operations, prologues, inline assembly and instruction
encoding. ARMv7 still excludes its scratch pair from typed values and retains
its existing float-size acceptance rule.

The shared helpers remove 91 net maintained compiler lines. Both ARM passes
still charge the same work, visit functions and blocks in the same order, and
require the writing pass to reproduce measured instruction offsets. Register
and aggregate errors retain their original first-error fields and output-owner
behavior. This is a source-size change, with no timing or memory claim.

Temporary comparisons match 65 complete encoded images and 217 full diagnostic
tuples on x86-64, AArch64 and ARMv7, including function/block/instruction offsets,
relocations and deterministic work counts. Added aggregate cases cover nested
stack-record copies and arrays with 0, 1, 2 and 17 elements across each implemented
Linux, Android and Windows row; x86 Android retains its explicit rejection.
These images are correctness comparisons, not CPU execution or timing evidence.
Generated fixture C/header output grows by 53 lines on x86-64, 53 on AArch64
and 35 on ARMv7, including the concrete callback declarations. The native
encoder sources do not contribute files to the published bootstrap manifest.

Together with the accompanying callback-name correction, maintained compiler
source falls from 205,939 to 205,855 physical lines. Published bootstrap C/header
output grows from 418,702 to 418,711 lines; those nine added lines belong to the
C emitter correction. All 272 retained cases execute without reused results.
The bootstrap update and independent proof both pass for all 97 roots in the
exact published manifest layout.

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

An 80% compiler-source reduction would leave about 41,171 lines and remove 164,684.
All `targets/` code is only 8.9% of the compiler. Even counting the entire
shared `machine/` and `objects/` folders gives 36,190 lines, or 17.6%. Those
folders cannot account for an 80% whole-compiler reduction, and most of their
code implements necessary behavior rather than duplication.

A scan of exact cross-file 12-line windows covers 1,483 source lines, about
0.72% of the compiler. Method: trim whitespace, omit blank lines, line comments
and import lines, and retain windows containing at least 240 characters.
Count each covered line once per file. This is an indicator of obvious
sharing candidates, not a net deletion estimate: one implementation must
remain, and equivalent algorithms with different spellings are not counted.
The strongest pair is the AArch64/ARMv7 encoder pair, covering 324 matching
lines per side; x86-64/AArch64 covers 267.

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

The ARM encoders also share their complete verification, measure/write and
publication lifecycle in `machine/encode.zi`, while each keeps its instruction
pass and target checks. All native encoders return `MachineEncodeResult`;
machine stages and container writers construct empty diagnostics through
`MachineNoDiagnostic` in `machine_ir.zi`.

The native and target-neutral views borrow one code buffer from the enclosing
encoder owner. Instruction ranges are measured in their final record format;
the writing pass must reproduce them before their vector is transferred to
the output. Block offsets are also transferred. Compact function records are measured
directly; the canonical entry-offset view is filled once after writing.
Image relocation conversion reuses the encoder's existing one-source-per-
instruction lookup instead of allocating another linked index. Cached images
still own their code bytes independently.

For nonempty tables the code/range/block/relocation changes remove up to six allocations per
encoding. With
`C` code bytes, `B` blocks, `I` instructions and `R` source
relocations, the eliminated duplicate logical storage is
`C + 8B + 20I + 4R` bytes. This counts payload, excluding allocator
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

Static ARM segment planning uses a concrete shared layout record and planning
functions, with one compiled preparation and finishing implementation. It
shares the startup-size calculation, runtime placement bounds, read-only
alignment, writable page separation and published layout fields. Target
wrappers measure their own runtime between
the shared preparation and finishing phases, retaining each original limit
and relocation diagnostic order. ELF32/ELF64 headers and machine instructions
remain in their target folders. This removes another 55 net physical compiler
source lines after including the shared helpers. Temporary comparisons match
96 complete ARM ELF images, 96 QEMU execution results and 32 existing ARMv7
target-gap diagnostics across Linux/Android rows, checked/plain code, finite
and unbounded fuel, and 0/1/17/256 globals. This extraction establishes source
reduction and behavior equivalence, without a timing or memory claim.

## Compact function layout

The encoders measure directly into the function records they publish, instead
of retaining separate begin/body/end tables and copying them into a second
record vector. x86-64 also folds frame/cold offsets into those records. The
writing pass must reproduce every recorded offset. Function entry offsets for
`MachineImage` are filled once after writing; no body/end tables are rebuilt.

x86-64 ordinary function records shrink from 200 to 40 bytes. Inline-assembly
unwind frames (160 bytes each) live in a sparse vector, with a four-byte index
per function only when the image contains inline assembly. PE layout validates
those indices before reading the unwind records. Normal functions retain the
same generated code, prologues and Windows unwind bytes.

For `F` functions and `A` actual inline-assembly functions, simultaneous
function-metadata payload changes from `240F` bytes (five temporary offset
arrays plus published records) to `48F` when `A=0`, or `52F + 160A` when
`A>0`. The ordinary-function case removes 80% of this specific payload and
reduces its allocations from six to two. ARM function metadata changes from
`48F` to `32F`, with four allocations becoming two. These counts exclude
allocator overhead and other encoder data; they do not describe total memory
or timing. Measure-only payload stays `40F` on x86-64 and `24F` on ARM.

Shared layout preparation, duplicate-relocation diagnostics, offset agreement,
owner release and owner exchange replace repeated target implementations.
Target instruction selection, loop heads, cold traps and inline prologues
remain explicit. The seven affected compiler files have 91 fewer maintained
physical lines after adding the shared helpers.

Temporary before/after probes cover 48 allocated programs across the three
CPUs, with 1/2/17/257 functions, checked/plain and executable/loaded modes.
Code bytes, function/block/instruction offsets, canonical sections,
relocations and x86-64/AArch64 work counts match. Eighteen ELF/PE images also
match byte for byte, including inline-assembly saves of RBX, R12 and XMM6;
the inline Linux executable returns 42 before and after. These are correctness
comparisons, not performance benchmarks.

## Dataflow scheduling

Register allocation builds inverse CFG edges once and propagates changed
live-in sets through a unique pending-block queue. Changes killed within a
block do not schedule its predecessors. The live-in/live-out equations and
allocation decisions stay the same. Queue records and predecessor edges use
`8B + 8E` bytes of logical payload for `B` blocks and `E` edges; their vectors
are reused across functions and released with allocator scratch storage.

The allocated-program verifier remains independent. Its value-state lattice
and transfer checks use their own pending queue, ordered to reproduce the
previous ascending-block scans and waves. This preserves the first diagnostic
when several blocks are malformed. The heap adds up to `8B` bytes of logical
payload alongside the verifier's existing states and pending flags. Queue
construction and operations remain charged to the explicit work limit.

Temporary comparisons cover forward/reverse chains with 1/2/17/65/257 blocks
on all three CPUs, plus six pressure, spill, merge and loop fixtures. All 36
complete allocation tables match. Another 465 comparisons, including 453
malformed cases, preserve every diagnostic field and first-error location.
For the 257-block x86-64 chain, the minimum
public allocation work budget changes from 255,994 to 256,251 in forward
order and from 432,533 to 256,505 in reverse order. The difficult ordering
needs 40.7% less budget; the straightforward ordering adds 0.10% bookkeeping.
These are deterministic work-limit comparisons, not elapsed-time or total
compiler performance measurements. The queues add maintained source while
removing repeated dataflow work; this optimization does not shrink features.

## Indirect-call fuel validation

The allocated verifier computes address-taken and entry-fuel facts before
checking calls. All indirect calls have the same fuel obligation, so the
first indirect call now proves that obligation once; later indirect calls
reuse the successful proof. Direct-call checks stay in their original order.
An unfueled address-taken function still rejects the first indirect call,
and an earlier invalid direct call keeps its diagnostic. No new state is
shared with allocation, and no checks are omitted from the common proof.

For `F` functions and `C` indirect calls, target checks change from `F*C`
visits to at most `F`. Temporary comparisons cover 144 graphs across the three
CPUs, 2/17/65/257 candidate targets, 1/17/257 calls and four fuel/addressing
forms. Every complete diagnostic tuple matches, including an unfueled target
whose address is never taken and a direct failure before an indirect call.

For 257 targets and 257 indirect calls, the minimum public fuel-verification
work budget changes from 69,395 to 3,347. This is a work-limit comparison,
not a timing measurement or a percentage for the whole compiler.

## Trivial dataflow cases

A function with no virtual values has empty live sets, so liveness construction
now returns before scanning items or building its predecessor queue. Fuel
validation records which blocks contain a valid fuel check during the existing
form-validation scan. When every block has one, every cycle is already covered:
the verifier avoids a second instruction scan and cycle-search storage. Mixed
CFGs retain the independent cycle search and its diagnostics.

The latter path removes five nonempty scratch vectors, plus the successor
vector when edges exist, from each qualifying fuel-validation call. Their
logical payload was `14B + 4E + 4` bytes for `B` blocks and `E` edges; this
excludes backing-capacity slack and allocator overhead. The no-virtual path
avoids constructing `8B + 8E` bytes of liveness queue records; capacity reused
from earlier functions is released with allocator scratch.

Temporary comparisons preserve all 72 allocation tables for empty-valued
functions across the three CPUs, 1/17 functions, 1/17/257 blocks, both block
orders and full/entry-only fuel coverage. The earlier 36 allocation tables,
465 allocated diagnostics and 144 fuel diagnostics also match. The 257-target,
257-indirect-call fuel work threshold falls again, from 3,347 to 2,060; the
initial threshold was 69,395. These are structural work and storage reductions,
with no whole-compiler timing claim.

## Indexed interval-use lookups

Register allocation already writes each root's uses in nondecreasing position
order. Block intervals and later splits retain contiguous slices of that
order. A shared lower-bound search now skips earlier positions when finding
the next required use, dividing an interval and reconciling a split boundary.
Endpoint queries remain constant-time, and no index or cursor storage is
added. Required-use selection and duplicate-position split boundaries retain
their original order.

The split-boundary lookup also stops at the current block's last position,
instead of scanning every use of every coalesced member throughout the
function. Its scan covers the queried position window after a logarithmic
prefix lookup. Temporary checks against the original scans cover more than
5.30 million required-use queries, 4.34 million interval splits and 280,000
coalesced boundary queries, including empty slices, duplicate positions, lists
with thousands of uses and extreme position values.
These are algorithm and behavior checks, with no whole-compiler timing claim.

## Relocation-owner lookups

The x86 image measurer validates ordered, disjoint function ranges, and the
relocation resolver already advances through those ranges in field order.
Prologue checks now reuse that owner instead of scanning every function for
each field. This removes the repeated function search without adding storage
or changing stack, arena, fuel or cold-trap checks. Range lookup work follows
the existing linear pass over functions and relocations.

Temporary comparison with the original scan covers more than 5.68 million
queries, including empty functions, alignment gaps and fields near the image
size limit. Executable comparisons also cover checked and unchecked chains
of up to 257 functions, with finite and unbounded fuel on Linux and Windows.
These checks establish behavior and range-search reductions, with no
whole-compiler timing claim.

## Remaining feature-preserving work, in priority order

| Area | Evidence and proposed boundary | Acceptance |
| --- | --- | --- |
| Encoder lifecycle | Compact function layout, preparation, offset agreement, owner release/exchange and the shared section builder are implemented. Type-member layout and scalar normalization live in `machine_ir.zi`; both verifiers use its relocation predicates, and the 64-bit encoders share relocation consumption and scratch constraints through `encode.zi`. Typed value-register checks, aggregate member traversal, the ARM function/block/instruction walk, measure/write lifecycle, native result record and empty diagnostic constructor are shared. x86-64 keeps its cold-trap and inline-frame orchestration. Share further orchestration only where target state and failure ownership remain explicit. | Identical deterministic images, error locations, size limits and failed-output ownership behavior on all three targets. Measure net source reduction after paying for shared helpers. |
| Image planning | Canonical function/global offsets, section validation, global initializers, static ARM data/fuel/trap state and ARM segment/text planning are shared. Further common container work should move only where it removes net duplication after paying for target hooks. `x86_image.zi` retains its dynamic linking, archives and host policy. | Preserve page alignment, permissions, zero fill, initialization order and relocation overflow rejection. Keep current dynamic linking and foreign-call support where implemented. |
| Instruction descriptions | Parameter, vector, print and SIMD records, lane/operation IDs and shape kinds now have one definition in `ir.zi`; parameter-tail access also lives there. Width/sign/opcode decisions still recur in the target encoders and inline-assembly validation. Use shared descriptors for operand roles, legal widths and effects, with per-target encoding forms. Extend the current `MachineOpcode`, ABI and SIMD metadata instead of creating another semantics model. | Existing encoder and malformed-input cases remain equivalent; measure generated tables as well as handwritten source and build cost. Keep allocator and post-allocation verifier independent. |
| Checked source export | C has separate expression/statement emitters, while `go_backend.zi` and `ts_source.zi` own large traversals. `portable_body.zi` already shares some body handling. Native lowering and C range analysis share the IR depth-first expression walker; exporters use the same parameter records. Extend it for control-flow walking and checked evaluation order; keep language-specific type spelling, integer rules, exceptions and runtime operations in their respective folders. | Existing C/Go/TS execution, source maps and supported roundtrip fixed points retain their behavior. Do not route source exporters through machine IR or erase language-specific semantics. |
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
