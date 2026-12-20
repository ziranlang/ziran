# Independent wire framing boundary

Run `python3 tests/zx-image/wire_framing.py` after building
`make -j1 runner-portable runner-core build/ziran-compile`. The C99 consumer
itself needs only a C compiler and `src/zx/wire.h`, `descriptors.h` and `ssa.h`; it links neither
the compiler nor `libzx.a`, runtime context, provider or guest compatibility module.

The driver reads the reference vector directly from the current specification,
rejects malformed container headers, padding, lengths, opcodes, result tags,
operand spans, truncations and trailing bytes, and scans actual C99 and
TypeScript saved images under AddressSanitizer and UndefinedBehaviorSanitizer.
The scanner bounds each record before reading or skipping it, checks selected
pool/table references and initializer ownership, and derives operation/type
identifiers and instruction headers from the existing definitions. There is no
second opcode table or alternate image version.

This is a first independently buildable conformance boundary, not the complete
ZX verifier or an authorization to execute its output. It does not validate SSA
intrinsic operand use/definition or dominance, instruction-specific operand types,
calling conventions, dependency cycles or host capabilities.

`python3 tests/zx-image/descriptor_fixtures.py` builds only the independent C99
scanner and runs revision 1/2 descriptor fixtures under ASan/UBSan. Add
`--production` after rebuilding the compiler to check the same fixtures with
the production reader. These cover every descriptor tag, text references,
flags, count overflow, truncation, optional masks at arities 0/1/31/32/33,
and actual earlier record starts. Export offsets must also name record starts;
revision 1 permits only `none`. `wire_framing.py` includes these dual-reader checks.
The shared reader borrows wire bytes and owns a sorted entry-start index;
production alone materializes the validated words into runtime storage.

`python3 tests/zx-image/ssa_fixtures.py` builds only C99 and checks the shared
`ssa.h` graph core against an independent block-removal reachability oracle.
It exhaustively covers two-successor graphs through four blocks, invalid and
unreachable graphs, and a 10,000-block chain without recursive traversal.
Image fixtures cover same-block forward/self references, unknown IDs,
diamonds with missing dominance, block-parameter transfers, loops, invalid
edges and terminators, and dominating definitions serialized after their uses.
Add `--production` within the coordinated compiler slot to require the same
accept/reject results from the production reader's graph inspection.

The scanner collects all block parameter and nonvoid-result declarations
before checking neutral wire operands and edge arguments. Edge arguments use
the source block's definitions; edge arities match destination parameters.
The shared tree builder checks targets and reachability before computing
dominance, and the shared availability predicate checks strict same-block
ordering without rejecting later-serialized dominating blocks. Production
keeps its lazy second decode and runtime storage decisions.

Intrinsic operand roles still depend on the existing runtime policy schema;
they remain production-only validation. This boundary does not duplicate that
schema or claim a complete independent semantic verifier. Signature/type
agreement, intrinsic references, capability/provider checks and full runtime
neutrality remain separate work.

The C99 memory consumer exercises allocation, zeroed allocation, resize,
copy, comparison, fill, free and typed loads/stores. The independent reader
checks selectors, operand counts and result types against the shared current
memory schema. Nine mutations (selector, result and count for each operation
family) must fail in both this reader and the current semantic reader. The
unchanged saved memory body executes on core and the TypeScript consumer.

The current semantic reader must still validate executable images. Location
records are framed as specified; current runtime readers reject nonempty location
tables, so these checks make no execution support claim for them.

The shared `wire.h` header owns the container/type descriptor declarations,
instruction header helpers, wire opcode/type tables and neutral memory selectors
and shape rules. It includes only C99 standard headers. The dependency check rejects runtime loading headers,
execution IR metadata and instruction bodies in this consumer's include closure.
Current `image.h` and `ops01.h` consume the same definitions; the test contains
no second declaration set.

The repository split remains unfinished. `ops01.h` still combines execution IR
metadata with language intrinsic operand roles/selectors and provider interfaces.
`image.h` exposes runtime memory loading; `platform/image.h` owns host-file APIs.
The full `read01.h` checker allocates runtime values and lowers directly into execution structures. A future
standalone wire package needs the remaining shared neutral schema definitions
and a semantic validation interface without those runtime or provider dependencies.
This test measures the present boundary while retaining one evolving ZX01
specification and the existing definitions.
