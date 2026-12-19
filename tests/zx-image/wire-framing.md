# Independent wire framing boundary

Run `python3 tests/zx-image/wire_framing.py` after building
`make -j1 build/ziran-compile`. The C99 consumer itself needs only a C compiler
and existing `src/zx/wire.h`; it links neither the compiler
nor `libzx.a`, runtime context, provider or guest compatibility module.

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
use/definition, dominance, instruction-specific operand types, public descriptor
reference semantics, calling conventions, dependency cycles or host capabilities.
The current semantic reader must still validate executable images. Location
records are framed as specified; current runtime readers reject nonempty location
tables, so these checks make no execution support claim for them.

The shared `wire.h` header owns the container/type descriptor declarations,
instruction header helpers and wire opcode/type tables. It includes only C99
standard headers. The dependency check rejects runtime loading headers,
execution IR metadata and instruction bodies in this consumer's include closure.
Current `image.h` and `ops01.h` consume the same definitions; the test contains
no second declaration set.

The repository split remains unfinished. `ops01.h` still combines execution IR
metadata with semantic operand roles, intrinsic selectors and provider interfaces.
`image.h` exposes runtime loading and host-file APIs. The full `read01.h` checker
allocates runtime values and lowers directly into execution structures. A future
standalone wire package needs the remaining shared neutral schema definitions
and a semantic validation interface without those runtime or provider dependencies.
This test measures the present boundary while retaining one evolving ZX01
specification and the existing definitions.
