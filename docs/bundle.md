# ZX image format

A ZX image is the portable linking and execution boundary. The image contains
module identity, typed export interfaces, instructions and binary resources.
The same format carries libraries, console programs, services and UI entries.

## Container

A current compiler writes `ZX02` followed by the little-endian 32-bit version
`2`. Unless specified otherwise, table counts, indices and instruction operands
are unsigned little-endian 32-bit words. Table indices begin at zero.

| Section | Records |
| --- | --- |
| Strings | Count, then a code-unit count and little-endian UTF-16 units per string. |
| Modules | Count, then a string ID, initializer function index, global slot count and export count per module. Each export gives a name string, slot, signature string and value type. |
| Functions | Count, then the name string, defining module, argument count and types, result type, capture/local/register counts, and instruction count per function. Each instruction gives an opcode, operand count and that many operands. |
| Entry points | Root module index, then signed global slot indices for the program and UI view. A slot of `-1` means the corresponding entry is absent. |
| Resources | Count, then a length-prefixed MIME type and length-prefixed opaque bytes per resource. Resource lengths count bytes. |

The native loader validates records and consumes the complete image before
execution. Resources retain their bytes through compilation and linking.
A platform renderer decodes image resources when the UI requests them.

## Compact records in web builds

A precompiled web build retains every instruction in the ZX image. The web
packager can set bit 31 in two record lengths. Module, entry and resource
records remain unchanged. Both the native loader and the web runtime accept
these forms. Ordinary `ziran build --target zx` and `ziran encode` continue to
write the original fixed-width records.

- A flagged string length gives the UTF-8 byte count in bits 0 through 30.
  A leading byte-order mark represents U+FEFF. Strings containing unpaired
  surrogates or requiring as many UTF-8 bytes as UTF-16 bytes keep their
  UTF-16 representation.
- A flagged instruction count gives the instruction count in bits 0 through
  30. A fixed-width word follows with the total number of operands in the
  function. Opcodes and operands use unsigned LEB128 with a 32-bit limit.
  Fixed operand counts come from `src/zx/instructions.def`. For instructions
  with variable arity, an unsigned LEB128 operand count follows the opcode.
  The loader checks the total and applies the same instruction validation to
  both encodings.

Ship the web loader and its integrity-matched image together. Older readers
that predate compact records require the ordinary ZX build.

## Build and inspect

```sh
./ziran build examples/greetings/main.ts -o build/greetings.zx
./ziran inspect build/greetings.zx
./ziran inspect build/greetings.zx --details
./ziran run build/greetings.zx
```

`inspect` accepts `-` to read a binary image from standard input. With
`--details`, the JSON includes the format version, string count, section
layout, module initializers, export slots and kinds, a `functionTable` and
`resources`. Offsets start at byte zero. Section sizes include table counts.
Each module record covers its header and exports, and each function record
includes its instructions. Resource ranges cover just the payload bytes.

Module inspection includes a language-agnostic `identity` ending in `.zx`,
`cSource` when the module records a C source, and `nativeBindings` collected
from its own compiled instructions. Export `slot` and ZX value `kind` are
included with or without `--details`. The existing `id` and `type` fields
remain for linker and frontend compatibility. Inspector interfaces use the ZX
identity and value kinds, without rendering frontend declaration signatures.
The opened image's actual path identifies its root module.

Rebuild old scene executables from their TypeScript or TSX sources. Keep the
application identity and durable data keys when replacing an existing app.
The scalar store migrates the earlier integer-only SQLite table transactionally,
keeping each instance ID, key and value. A conflicting value leaves the old
and current tables intact for reconciliation.
