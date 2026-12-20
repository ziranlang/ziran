# Independent wire framing boundary

The [standalone package contract](../../spec/standalone/README.md) exports the
canonical specification, seven wire headers, C99 CLI and fixture sources by an
explicit path mapping. Its own Makefile and conformance driver run without
compiler, engine, Node or generated production artifacts. The SDK integration
suite below additionally compares production acceptance and execution.

Run `python3 tests/zx-image/wire_framing.py` after building
`make -j1 runner-portable runner-core build/ziran-compile build/zx-reader.wasm`.
The execution check explicitly loads this current reader artifact so the suite
does not trigger a competing SDK build. The C99 consumer
itself needs only a C compiler and `src/zx/wire.h`, `descriptors.h`, `ssa.h`,
`capabilities.h`, `signatures.h`, `intrinsics01.h` and `builtin_ids.h`; it links neither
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
ZX verifier or an authorization to execute its output. General non-memory
instruction typing, dependency cycles and host availability remain unchecked.

`python3 tests/zx-image/descriptor_fixtures.py` builds only the independent C99
scanner and runs revision 1/2 descriptor fixtures under ASan/UBSan. Add
`--production` after rebuilding the compiler to check the same fixtures with
the production reader. These cover every descriptor tag, text references,
flags, count overflow, truncation, optional masks at arities 0/1/31/32/33,
and actual earlier record starts. Export offsets must also name record starts;
revision 1 permits only `none`. `wire_framing.py` includes these dual-reader checks.
Callable property records use function flag `0x20`, followed by one earlier
object reference after any optional-parameter mask. Fixtures cover empty and
populated objects, nested callables, both flag words, every other descriptor
kind, interior/self/forward/absent references, malformed flags and truncations.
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

`python3 tests/zx-image/signature_fixtures.py` checks supported callable types,
calling conventions, initializer contracts, entry/return/edge type agreement,
direct calls, closure captures and argument-pack projection. The pure signature
reader supplies borrowed wire views to production's parameter adapter.

`python3 tests/zx-image/intrinsic_fixtures.py` checks existing compatibility IDs,
selectors, exact/minimum arity, operand groups, text and dyn SSA references,
retired holes, builtin bounds and exact result proofs. Both suites support
`--production` after the coordinated rebuild. Production consumes the same
roles, result proofs and builtin declarations; execution-specific checks and
storage remain in its adapter. The compatibility schema records existing debt;
adapter extraction may retire entries without reusing their IDs. This does not
claim complete semantic verification or full runtime neutrality.

`python3 tests/zx-image/capability_fixtures.py` builds only C99 and validates
revision 1/2 import declarations and `host.bind` references. Add `--production`
in the compiler slot to require identical decisions from graph inspection.
The shared `capabilities.h` reader accepts the current three provider families,
their Android service scopes, ABI `1` and convention-1 `(dyn pack) -> dyn`
signatures. It bounds all declaration indices, rejects empty/NUL operation
names and duplicate bindings, and compares exact UTF-16 units across distinct
text IDs. Android scope does not distinguish duplicate operations in the same
provider family. The same provider-name table feeds the current encoder.

Import validation describes an image's declared host requirements. It neither
installs providers nor authorizes a binding. Registration and target-specific
provider availability remain production host checks; no guest language
identity or compatibility behavior enters this wire reader.

The C99 memory consumer exercises allocation, zeroed allocation, resize,
copy, comparison, fill, free and typed loads/stores. The independent reader
checks selectors, operand counts and result types against the shared current
memory schema. Nine mutations (selector, result and count for each operation
family) must fail in both this reader and the current semantic reader. The
unchanged saved memory body executes on core and the TypeScript consumer.

`python3 tests/zx-image/memory_operand_fixtures.py` additionally checks declared
SSA operand types for every load/store kind and memory selector. Addresses
must be `i32`; stored values and dynamic text/byte inputs match the shared
`wire.h` schema already used by production. Definitions retain their wire
types until deferred SSA checks, including cross-block uses. Add `--production`
in the compiler slot for matching acceptance of valid and malformed bodies.

The current semantic reader must still validate executable images. Location
records are framed as specified; current runtime readers reject nonempty location
tables, so these checks make no execution support claim for them.

The shared `wire.h` header owns the container/type descriptor declarations,
instruction header helpers, wire opcode/type tables and neutral memory selectors
and shape rules. It includes only C99 standard headers. The dependency check rejects runtime loading headers,
execution IR metadata and instruction bodies in this consumer's include closure.
Current `image.h` and `ops01.h` consume the same definitions; the test contains
no second declaration set.

The repository split remains unfinished. `read01.h` includes `ops01.h`, which
includes `opcodes.h`, `guard_ids.h` and `instructions.def`. Intrinsic operand
roles/selectors and result proofs still depend on this execution metadata;
the independent scanner deliberately does not import it. `parameter01`, the
signature loop in `load01` and `resolve_call01` still validate general callable
types and signatures while allocating/lowering into runtime storage. Host
availability is checked through `bindings->visit` and provider implementations,
separately from portable import declarations. `format.ts` still calls
`reader.ts`, which loads the production `zx-reader.wasm`; the standalone
scanner does not yet replace that semantic reader.
`image.h` exposes runtime memory loading; `platform/image.h` owns host-file APIs.
The full `read01.h` checker allocates runtime values and lowers directly into execution structures.
The extractable package still needs the remaining neutral schema definitions
and semantic checks without those runtime or provider dependencies before it
can claim complete semantic validation.
This test measures the present boundary while retaining one evolving ZX01
specification and the existing definitions.
