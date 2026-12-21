# Independent wire framing boundary

Initialize the recorded specification with `git submodule update --init -- spec/zx-spec`.
Run `make -C spec/zx-spec check` for the independent suite. The SDK links its
specification, wire headers, C99 CLI and fixtures to that checkout. Update the
Git pin together with affected consumers. The SDK integration suite below
additionally compares production acceptance and execution.

Run `python3 tests/zx-image/wire_framing.py` after building
`make -j1 runner-portable runner-core build/ziran-compile build/zx-reader.wasm`.
The execution check explicitly loads this current reader artifact so the suite
does not trigger a competing SDK build. The C99 consumer
itself needs only a C compiler and `src/zx/wire.h`, `descriptors.h`, `ssa.h`,
`capabilities.h`, `signatures.h`, `intrinsics01.h` and `builtin_ids.h`; it links neither
the compiler nor `libzx.a`, runtime context, provider or guest compatibility module.

Every reader here consumes the same ZX01 encoding. The header's
feature word is exactly `7`. Each function starts with a byte length that
excludes itself, covers its block padding and is a multiple of four. Each
instruction is a little-endian `u16` header (opcode, result type, operand
width 1/2/4 and operand count) followed by its operands at that shared width.
A count of three or more follows as a shortest unsigned LEB128. Only the two
value operands of operations 12–26 are stored as `next - 1 - id` modulo 2³²,
where `next` counts the IDs defined earlier in the function.
Each block starts with a shortest unsigned LEB128 parameter count, one byte
per parameter type and a shortest unsigned LEB128 instruction count. Text
records use canonical ASCII bytes or exact UTF-16 units as specified in the
shared wire contract. Every block ends with zero to three zero bytes, so the
next record is aligned to four bytes. All readers here decode instructions with the shared
`zx01_decode_instruction`/`zx01_operands` helpers in `wire.h`. They restore
logical IDs before any SSA, type or arity check.

The driver reads the reference vector from the current specification. It
requires that vector to equal the independent fixture producer and
`spec/zx-spec/examples/library.zx`. It then checks that the independent
scanner reports the documented return at byte 106 and text padding at byte 25.
The malformed images come from one table, `reference_mutations`. It covers
magic, revision, size and the feature words `0` through `6` and `8`, plus text count
and size overflow, nonzero text and block padding, an out-of-range
initializer, and function lengths 0, 20, 23, 25, 28, 32, 56 and `0xfffffffc`.
It also covers an unknown opcode or result type, width code 3, two- or
four-byte widths without operands, a zero or unterminated LEB128 count,
operands truncated before the function end, every truncation and a trailing
word. The driver also scans actual C99 and TypeScript saved images under
AddressSanitizer and UndefinedBehaviorSanitizer. For each image, the
independent scanner and the production inspector must count the same
instructions. The scanner bounds each record before reading or skipping it.
It checks selected pool and table references and initializer ownership. It
also requires each function to end exactly at its length. It derives
operation and type identifiers from the existing definitions. There is no
second opcode table, alternate image version or runtime translation layer.
Old images are rebuilt from source.

`python3 tests/zx-image/run.py` feeds the same `reference_mutations` table to
the production runtime: a `libzx.a` consumer with no compiler, provider
registry or file loader. It also feeds the table to `ziran-compile inspect`,
so the independent scanner, runtime and inspector reject identical inputs.
It loads the reference vector and the documented `(i32, i32) → i32` block,
`0c 82 01 00` then `52 40 02` and one padding byte, both eagerly and
resident. It requires the inspector to report that add as `[0, 1] → 2` in
four bytes and the return as `[2]` in three bytes.
`inspect_graph` checks every inspected image's byte spans against the wire.
Each function's `offset` and `size` include its length word, and functions
tile the function table. Each instruction's `offset` and `size` tile its
block. Only zero padding follows the last instruction, up to the next
four-byte boundary. Saved TS and C99 bodies also run on the TypeScript
consumer; the C99 body also runs on the core runner. `web-contract.ts`
requires the web header gate to accept only feature word `7` under both
revisions at a nonzero byte offset. It also requires the browser host cache
to rebuild after a linked `wire.h` changes.

The same 37 metadata fixtures also run through the independent scanner,
production inspector and browser reader. They cover exact text units including lone surrogates,
canonical width selection, padding, count encodings and the 127/128 and
255/256 parameter and instruction boundaries.

This is a first independently buildable conformance boundary, not the complete
ZX verifier or an authorization to execute its output. General non-memory
instruction typing, dependency cycles and host availability remain unchecked.

`python3 tests/zx-image/descriptor_fixtures.py` builds only the independent C99
scanner and runs revision 1/2 descriptor fixtures under ASan/UBSan. Add
`--production build/ziran-compile` after rebuilding the compiler to check the same fixtures with
the production reader. These cover every descriptor tag, text references,
flags, count overflow, truncation, optional masks at arities 0/1/31/32/33,
and actual earlier record starts. Export offsets must also name record starts;
revision 1 permits only `none`. `wire_framing.py` includes these dual-reader
checks for every fixture suite below.

`python3 tests/zx-image/run.py` also runs the descriptor fixtures through the
browser's WebAssembly reader. A typed promise (tag `8`) refers to an earlier
record that describes the resolved value. The opaque promise scalar (kind `11`)
has no result descriptor. `sh tests/zxv/run.sh` checks that the compiler keeps
the result type through descriptor merging, generated bindings and binary imports.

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
`--production` after the coordinated rebuild; `wire_framing.py` runs both with
the production inspector. Production consumes the same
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
memory schema. The first load, store and memory instruction start where the
production inspector also reports that operation. The test then mutates each
instruction in place, within the inspector's byte span. It sets the selector
to all ones at the instruction's operand width, changes the header's result
type to `bool`, and clears the header's width and count codes. All nine
mutations must fail in both this reader and the current semantic reader. The
unchanged saved memory body executes on core and the TypeScript consumer.
`python-strings.py` likewise finds a real guarded-iterator intrinsic through
the inspector. It rewrites only the selector at that instruction's compact
width.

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
`ZX01_FEATURES`, the compact instruction encoder and decoder, wire opcode/type
tables and neutral memory selectors and shape rules. It includes only C99 standard headers. The dependency check rejects runtime loading headers,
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
