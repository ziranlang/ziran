# ZX image format

A ZX02 image packages modules, typed exports, instructions and resources for a
library, console program, service or UI. For revision 3, see the
[experimental ZX03 specification](../plans/zx03/image.md).

## Container

The eight-byte header is `5a 58 30 32 02 00 00 00`. Bytes 0–3 spell `ZX02`
in ASCII. Bytes 4–7 encode revision `2`. The string count begins at byte 8.

Unless specified otherwise, counts, indices and instruction operands are
unsigned little-endian 32-bit words. Indices begin at zero. Read the sections
below in order, with no padding between records. A word can begin at an
unaligned byte offset.

| Section | Records |
| --- | --- |
| Strings | Count, then a code-unit count and little-endian UTF-16 units per string. |
| Modules | Count, then a string ID, initializer function index, global slot count and export count per module. Each export gives a name string, slot, signature string and value type. |
| Functions | Count, then the name string, defining module, argument count and types, result type, capture/local/register counts, and instruction count per function. Each instruction gives an opcode, operand count and that many operands. |
| Entry points | Root module index, then signed global slot indices for the program and UI view. A slot of `-1` means the corresponding entry is absent. |
| Resources | Count, then a length-prefixed MIME type and length-prefixed opaque bytes per resource. Resource lengths count bytes. |

## Instructions and types

An ordinary instruction stores its numeric opcode, operand count and operand
words. For example, `12 00 00 00 01 00 00 00 03 00 00 00` encodes `RETURN`
(opcode 18) with one operand, register 3. In the [instruction definitions](../src/zx/instructions.def),
a negative operand count gives the negated minimum for a variable-length list.
Opcode zero and the internal `DIRECT` opcode are invalid in an image.

Export, parameter and result type words use `0` through `7` for void, number,
boolean, string, array, object, function and null, respectively. `255` is also
accepted. Only results may use `253` for async functions or `254` for Lua
functions. See the [runtime declarations](../src/zx/runtime.h).

## Validation

Each module initializer must reference a function. An export slot must belong
to its module. Functions need a valid module, at least one instruction and at
least as many locals as parameters. Each present entry slot must belong to the
root module. Encode an absent slot as `ff ff ff ff`.

MIME types have two nonempty parts separated by one slash. Each part uses
lowercase ASCII letters, digits, `.`, `+` or `-`. The resource payload is
opaque. The [native loader](../src/zx/load.c) rejects truncated records and
trailing bytes after the last section.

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
