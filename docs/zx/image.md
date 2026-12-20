# ZX portable image and instruction set

ZX has one evolving specification; no format releases have been published.
Current SDK commands and runtime readers accept only the ZX01 container defined
here, including its shared typed graph and instruction encoding. Rebuild older
applications from source; changing their magic or revision cannot convert them.

The [current implementation](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/README.md) supports a checked subset of the
operation space below. A reader rejects unsupported instructions and required
features before execution. Target-specific native code and profiling state
remain outside the portable image.

The runtime must contain zero source-language policy. Frontends lower syntax;
explicit compatibility modules own language conversions, object models,
indexing, exceptions and standard APIs. This includes JavaScript/TypeScript,
Lua, Python, Java, C and other frontends, across interpreter, headers,
instruction metadata, native/AOT helpers, backend dispatch, build inputs and
web execution. Shared numeric algorithms belong in the value-free C99 math
core; adapters own coercion and API coverage. Typed arithmetic, storage and
explicit calls are neutral mechanisms.

This requirement is **not yet satisfied**. The compatibility operations
documented below record existing observable behavior and outstanding extraction
debt; they do not freeze language policy into the neutral standard. See the
[inventory and strict completion gate](../../tests/runtime-neutral/README.md).
Conformance requires semantic review and saved-image/behavioral validation,
including the actual linked runtime. A baseline or a clean name search is
insufficient. No format or conformance freeze is claimed here.

<!-- zx-figure: pipeline -->

## Encoding

All words are unsigned little-endian 32-bit integers. `u64` is low word then
high word. Every index is zero-based in its indicated table. `none` is
`0xffffffff`, permitted only where marked `?`. `vec(X)` is one count word
followed by that many consecutive X records. `blob` is a byte count, exactly
that many bytes and the minimum zero padding to a four-byte boundary. No other
padding, optional tails, host structs, pointer values or implicit alignment.
The total size fits one word. Checked arithmetic precedes every allocation,
offset and multiplication. A reader must reject counts impossible in the
remaining bytes before reserving space.

| Byte offset | Header field          | Value                                     |
| ----------- | --------------------- | ----------------------------------------- |
| 0           | Magic                 | ASCII `ZX01`, bytes `5a 58 30 31`         |
| 4           | Revision              | `1` without descriptors, `2` with them    |
| 8           | Total bytes           | Entire image including header and padding |
| 12          | Required feature bits | `0` in this revision                      |

The following records occur in this order. Each row except Entry
is a vector of the indicated record. Field names without a nested record are
one word. Forward table references are allowed and checked after decoding.

| Table      | Record fields in order                                                                                                                               |
| ---------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| Text       | `vec16` consisting of a single word giving the number of UTF-16 code units, that many little-endian 16-bit units and two zero bytes for an odd count |
| Bytes      | `blob` for raw byte strings and resource payloads                                                                                                    |
| Signatures | `vec(type) parameters, type result, convention`                                                                                                      |
| Descriptors | Revision 2 only. A vector of public type records, with references measured in words from the first record. |
| Imports    | `text interface, text operation, text abiVersion, signature`                                                                                         |
| Modules    | `text identity, function initializer, vec(module) dependencies, vec(type) globals, vec(export) exports`                                              |
| Functions  | `module owner, text name, signature, captureCount, vec(block) body`                                                                                  |
| Resources  | `text mime, bytes payload`                                                                                                                           |
| Entry      | `module root, global? program, global? view` with global indices relative to root                                                                    |
| Locations  | `function, block, instruction, text file, line, column, vec(binding) names`                                                                          |

<!-- zx-figure: layout -->

- An export is `text name, global slot, descriptor?`. Revision 1 requires `none` in the third word. Revision 2 stores a descriptor word offset or `none` for an untyped export. Editor declarations derive from those descriptors.
- An object descriptor has tag `2`, a text name or `none`, and a vector of fields. Each field contains a text name, the word offset of an earlier descriptor, and flags. Bit 0 marks an optional field and bit 1 marks a read-only field. Readers reject every other bit.

Public descriptor tags occupy the low 16 bits; the high 16 bits must be zero.
Offsets count words from the first descriptor tag, excluding the table count.
Every child reference must name the start of a completed earlier record, never
an interior word, itself, a later record or `none`. Export references may name
any record start in the completed table, or `none`.

| Tag | Words after tag |
| --- | --- |
| 0 scalar | kind, in the existing public value-kind range 0 through 15 |
| 1 array | child descriptor offset |
| 2 object | text name or `none`, field count, then `(text name, child offset, flags)` per field |
| 3 function | parameter count, child offset per parameter, result child offset, flags, optional mask if flag `0x10` is set |
| 4 union | member count, child offset per member |
| 5 named | text name |
| 6 alias | text name, target child offset |
| 7 literal | kind (`1` number, `2` boolean, `3` string), text index of exact spelling |

Function flags permit only bits 0, 1 and 4. The optional mask uses bit `i` for
parameter `i`; bits beyond the parameter count must be zero. The mask remains
one word for arities of 32 or greater; no extra mask words are implied.
Descriptor text references use the text pool, excluding the bytes pool.

- A binding is `text name, value`. Names at a location describe the visible bindings until the next location in that block. Lines and columns start at one, columns count UTF-16 units. Locations sort by unique `(function, block, instruction)`. Keep binding data when required by reflection or the debug library. Files use reproducible module-relative names.
- Deduplicate identical text, bytes and signatures. Preserve UTF-16 units exactly. Identity, import and export names are nonempty and contain no NUL. Require unique module identities, export names within a module and import triples. String equality uses exact code units. Do not normalize names at load time.
- Modules are in initialization order. Link dependency components before their importers. Within a cycle use source dependency order in depth-first postorder, starting at root, visiting a module once. Emit only reachable modules. Allocate all slots before initialization. A read of an uninitialized slot traps unless the frontend has explicitly initialized it to a language value. The root may be a library with neither entry. A present entry references a callable export. Launch arguments and UI entry behavior follow the existing host interfaces.
- Convention `0` is exact positional parameters, convention `1` receives a single `dyn` argument pack and returns `dyn`. Convention `2` takes the same pack for single-result variadic callbacks. Convention `3` takes positional parameters and produces a promise for the async body. The pack holds the actual count and values, including zero arguments. Frontends implement missing parameters, extra arguments, Lua result expansion and default arguments explicitly. Initializers are capture-free, convention 0, `() → void`. They publish exports through slots. Lua chunk results bind the default export. The linker inserts entry adapters when signatures differ. A provider must match interface, operation, ABI version and signature exactly.
- A module may read another module's declared exported slots. Only the owner writes its slots. Exports with a callable signature hold a `fn` checked against that signature when bound. Typed direct links require matching parameter, result and convention records. Bindings that can be replaced must remain observable.

<!-- zx-figure: records -->

## Types, storage and control flow

| ID         | Type                  | Meaning                                                                                  |
| ---------- | --------------------- | ---------------------------------------------------------------------------------------- |
| 0          | `void`                | No result, forbidden for values and storage                                              |
| 1          | `bool`                | Exactly false or true                                                                    |
| 2, 3, 4, 5 | `i8, i16, i32, i64`   | Bit vectors, signed interpretation selected by operation                                 |
| 6, 7       | `f32, f64`            | IEEE binary32 and binary64                                                               |
| 8          | `dyn`                 | Dynamic ZX value, including nil or undefined, null and result packs                      |
| 9, 10      | `text, bytes`         | Immutable UTF-16 units and byte strings respectively                                     |
| 11         | `fn`                  | Checked function identity and captured cells                                             |
| 12         | `cell`                | Shared mutable location containing `dyn`                                                 |
| 13         | reserved              | Formerly `ptr`. A C address is an `i32` byte offset into linear memory                   |
| 14         | `handle`              | Opaque host reference with checked owner and lifetime                                    |
| 15, 16, 17 | `array, object, null` | Checked positional parameter types. Object accepts userdata under the shared runtime ABI |

A block is `vec(type) parameters, vec(instruction) instructions`. The first block
is the only entry, has no incoming edges and its parameters match the function
signature. Every block is reachable, contains at least one instruction and
ends in exactly one terminator. An edge is `block target, vec(value) arguments`.
Arguments are assigned simultaneously and match target parameter types exactly.
Within each function number definitions from zero in serialized block order,
first each block's parameters, then its non-void results in instruction order.
A use must be dominated by its definition, strictly earlier within a block.
Between blocks, every path from entry to use must pass through the defining
block. The defining block may be serialized after a block that uses it.
An edge uses its source block's values. Loop-carried values are parameters.

An instruction starts with one little-endian u32 header, followed by its
operand words. The result ID is implicit.

| Bits  | Meaning                                                    |
| ----- | ---------------------------------------------------------- |
| 0–7   | Opcode                                                     |
| 8–15  | Result type, including zero for void                       |
| 16–31 | Number of operand words, or `0xffff` for an extended count |

An extended count occupies the next u32 and must be at least 65,535. Exactly
that many little-endian u32 operands follow the header and any extension.
Nested vectors, including branch arguments, retain their own counts. Check
the entire operand span before reading or allocating it. Reject noncanonical
extensions, unknown operations, unsupported types and incorrect signatures.
A block needs at least 12 bytes and a function at least 32 bytes.
For example, `text.const` with pool index 7 is `0x00010902 0x00000007`.

<!-- zx-figure: instructions -->

The table below lists the contents of the operand vector. Lowercase
`x y z p c v` denote SSA IDs. Other fields are immediates designated by name.
`values…` consumes the rest of the vector, with no second count. `edge` includes
its internal count. Require exact length and type for every instruction. `T`
means the indicated type must agree at all uses in that row. `I` is an integer,
`F` is a float, `N` is either. Number ranges list opcodes in order. An instruction
with result `void` defines no value. All unlisted opcode numbers are reserved.

### Core operations

| Decimal | Operation                       | Operands                     | Result and constraints                                                                                                                                                                                              |
| ------- | ------------------------------- | ---------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1       | `const`                         | `bits`                       | `bool` or `N`, one word through 32 bits with unused high bits zero, two for 64 bits. Floats use their bit representation                                                                                            |
| 2       | `text.const`                    | `index`                      | `text` from its pool                                                                                                                                                                                                |
| 3       | reserved                        |                              | Retired byte-string constant                                                                                                                                                                                        |
| 4, 5    | `undefined, null`               | empty                        | `dyn` for the corresponding sentinel                                                                                                                                                                                |
| 6, 7    | `box, unbox`                    | `x`                          | `T → dyn` or `dyn → T`, excluding `dyn, void, cell`. Exact tag check, failed unbox throws, no implicit numeric conversion                                                                                           |
| 8       | `is`                            | `x type`                     | `dyn → bool` using the same tag test as unbox                                                                                                                                                                       |
| 9       | `convert`                       | `mode x`                     | `N → N`, modes below                                                                                                                                                                                                |
| 10      | `bits`                          | `x`                          | Equal-width numeric bit reinterpretation                                                                                                                                                                            |
| 11      | `select`                        | `c x y`                      | `bool, T, T → T`, both operands already evaluated                                                                                                                                                                   |
| 12–14   | `add, sub, mul`                 | `x y`                        | `N, N → N`                                                                                                                                                                                                          |
| 15–18   | `sdiv, udiv, srem, urem`        | `x y`                        | `I, I → I`                                                                                                                                                                                                          |
| 19, 20  | `fdiv, frem`                    | `x y`                        | `F, F → F`                                                                                                                                                                                                          |
| 21–26   | `and, or, xor, shl, lshr, ashr` | `x y`                        | `I, I → I`                                                                                                                                                                                                          |
| 27      | `compare`                       | `predicate x y`              | Matching numeric operands → `bool`. Booleans, pointers, functions, cells and handles permit only equality and inequality                                                                                            |
| 28      | `neg`                           | `x`                          | `N → N`                                                                                                                                                                                                             |
| 29      | `not`                           | `x`                          | `bool → bool`                                                                                                                                                                                                       |
| 30      | `global.get`                    | `module slot`                | Declared slot type                                                                                                                                                                                                  |
| 31      | `global.set`                    | `module slot x`              | `void`, x matches slot                                                                                                                                                                                              |
| 32–34   | `cell.new, cell.get, cell.set`  | `x` or `c` or `c x`          | `dyn → cell`, `cell → dyn`, `cell, dyn → void`                                                                                                                                                                      |
| 35      | `capture`                       | `ordinal`                    | `cell`, ordinal below captureCount                                                                                                                                                                                  |
| 36      | `closure`                       | `function values…`           | `fn`, exactly the declared number of cells in capture order                                                                                                                                                         |
| 37      | `call`                          | `function values…`           | Declared result and parameters, capture-free target                                                                                                                                                                 |
| 38      | `call.indirect`                 | `signature x values…`        | x is `fn`. Check signature at runtime before entry. Remaining operands match parameters                                                                                                                             |
| 39      | `host.call`                     | `import values…`             | Imported result and parameters, all effects assumed                                                                                                                                                                 |
| 40      | `resource`                      | `resourceIndex`              | `bytes` with the associated immutable MIME metadata                                                                                                                                                                 |
| 41      | `intrinsic`                     | `operation operands…`        | Closed semantic operation table below                                                                                                                                                                               |
| 42–46   | reserved                        |                              | Retired block-handle pointer operations                                                                                                                                                                             |
| 47, 48  | `load, store`                   | `kind x` or `kind x y`       | `i32 → T` or `i32, T → void` at byte address x. Kinds are listed under linear memory                                                                                                                                |
| 49–51   | reserved                        |                              | Retired block-handle pointer operations                                                                                                                                                                             |
| 52      | `host.bind`                     | `import`                     | `fn` bound to exactly the declared host operation                                                                                                                                                                   |
| 53      | `argument.pack`                 | `values…`                    | `dyn` pack of dynamic values with explicit count                                                                                                                                                                    |
| 54      | `argument.get`                  | `x ordinal`                  | `dyn` pack → `dyn`, zero-based, absent yields undefined                                                                                                                                                             |
| 55      | `argument.rest`                 | `x ordinal`                  | `dyn` pack → `dyn` pack from ordinal through end, possibly empty                                                                                                                                                    |
| 56      | `cell.renew`                    | `c x`                        | Rebind a local cell to fresh storage initialized to `dyn` x. Closures keep their previous storage. Captures cannot be rebound                                                                                       |
| 57–59   | reserved                        |                              | Retired block-handle pointer operations                                                                                                                                                                             |
| 60      | `function.check`                | `x signature`                | `fn → fn`, throws on mismatch                                                                                                                                                                                       |
| 61      | `line`                          | `line`                       | Record a source line for diagnostics                                                                                                                                                                                |
| 62      | `debug.info`                    | `first last names…`          | First instruction in a body that carries debugger metadata. Source line range and text ids for named captures, excluding the environment                                                                            |
| 63      | `debug.scope`                   | `line position (name cell)…` | Report the current line and source instruction position to the debug hook. Pairs bind text names to mutable local cells. Line zero denotes call entry                                                               |
| 64      | `env.cell`                      | none                         | `cell` for the initializer's implicit environment. At most once in an initializer entry block. It aliases the implicit environment on the initializer closure and leaves the public `() → void` signature unchanged |
| 65      | `memory`                        | `operation x y z`            | Linear memory operation from the rules below. Unused operands repeat x                                                                                                                                              |

### Terminators

| Decimal | Operation     | Operands              | Behavior                                                                                                                                              |
| ------- | ------------- | --------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- |
| 80      | `jump`        | `edge`                | Transfer to target                                                                                                                                    |
| 81      | `branch`      | `c edge edge`         | `bool`, true edge first                                                                                                                               |
| 82      | `return`      | empty or `x`          | Match function result exactly                                                                                                                         |
| 83      | `throw`       | `x`                   | Raise `dyn`, unwind to nearest active handler                                                                                                         |
| 84      | `tail`        | `signature x values…` | As indirect call with identical result type, replace current frame                                                                                    |
| 85      | `unreachable` | empty                 | Trap if executed, never permission for host undefined behavior                                                                                        |
| 86      | reserved      |                       | Retired dynamic tail call                                                                                                                             |
| 87      | `scope.exit`  | `edge`                | End lifetimes of block temporaries and jump. Preserve entry values, live dominating values and live cells. The entry block cannot use this terminator |

Terminators have type `void`. Protected evaluation uses the `TRY` intrinsic
with closures. Propagate exceptions through direct and indirect calls and
across host callbacks. A suspended instruction resumes with its value or the
original error. Neither path repeats any already completed effect.

### Numeric and memory rules

- Integer add, subtract, multiply, negate and left shift wrap modulo the width. Shift counts use their low `log2(width)` bits. Arithmetic right shift sign-extends. Signed division truncates toward zero, with remainder `x − quotient × y`. Zero divisors trap. Minimum signed value divided by minus one yields that minimum with zero remainder. Frontends emit stronger language checks before these operations where needed.
- Float operations round once to their indicated width, nearest with ties to even, retaining subnormals and signed zeros. `frem` uses a truncated quotient as in `fmod`. Preserve IEEE infinities and NaNs. No implicit reassociation, contraction or flush to zero. Arithmetic NaNs use canonical quiet patterns `0x7fc00000` and `0x7ff8000000000000`. Constants, bitcasts, negating the sign bit, loads and stores preserve the remaining bits.
- Compare predicates `0..1` are equal and unequal. `2..5` are signed less, less-or-equal, greater, greater-or-equal. `6..9` are their unsigned counterparts. `10..13` are the ordered float counterparts. With NaN only unequal is true. Compare references by identity. C addresses compare as unsigned `i32`.
- Conversion modes `0..8` are truncate integer, sign-extend, zero-extend, signed integer to float, unsigned integer to float, float to signed integer, float to unsigned integer, float widen and float narrow. Require the indicated direction and widths. Float-to-integer truncates toward zero, trapping on non-finite or out-of-range truncated values. A frontend implementing modulo conversions must lower the extra semantics explicitly.
- Memory is one linear byte array per runtime, little-endian, with unaligned loads and stores, as in Wasm. An address is an unsigned `i32` byte offset. The first 16 bytes are reserved, so address zero is the C null pointer. Accesses are not checked; a frontend that wants bounds, lifetime or alias checks emits them explicitly. Memory grows on allocation and never moves an address. Zero-length bulk operations touch no memory. Apply the [C99 data model](../c99.md) for layouts and library behavior.
- Load kinds `0..9` are u8, s8, u16, s16, i32, i64, f32, f64, pointer and dyn. Narrow integers extend to `i32`. A pointer load reads the low four bytes of an eight-byte pointer slot. Store kinds `0..7` are i8, i16, i32, i64, f32, f64, pointer and dyn. A pointer store writes the address and four zero bytes.
- A `dyn` value stored in memory occupies four bytes holding a marker derived from its address, and the value itself lives in a side table keyed by that address. A later byte write over the marker makes the entry stale. The collector drops stale entries and traces the rest. `copy` moves live entries with their bytes. A `dyn` load of memory without a live entry yields the Number zero.
- Memory operations `0..12`: alloc (bytes → address, zero on failure), free (address), resize (address bytes → address, C `realloc`), copy (to from bytes, overlap-safe), fill (address byte bytes), compare (left right bytes → −1, 0 or 1 by unsigned bytes), zeroed (count size → address), text (address → `dyn` text of NUL-terminated UTF-8), enter (bytes → frame address on the shadow stack), leave (bytes), length (address → bytes before NUL), data (address, `dyn` byte string: copy its units as bytes) and utf8 (`dyn` text → new NUL-terminated allocation). Operands are `i32` unless noted; free, copy, fill, leave and data return `void`.
- A module slot is `dyn` or `i32`. Only the owning module reads or writes an `i32` slot, which starts at zero.

### Effects and code motion

Instruction order within the selected path defines observable order. The
verifier derives the following conservative effects. Optimizers may remove an
effect only with a proof valid on every incoming path. Apply the union for
instructions that belong to several rows.

| Operations                                                                         | Minimum treatment                                                                                                                                  |
| ---------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| Constants, tag tests, bitcasts, comparisons, pure arithmetic and selection         | No externally observable effect. Keep dependencies on operands                                                                                     |
| Checked unboxing, conversions, integer division and remainder and signature checks | May throw. Prove safety before speculation                                                                                                         |
| Globals, cells, captures and memory                                                | Track reads and writes by alias set. Loads and stores may trap. A failed operation leaves the destination unchanged                                |
| Closures, boxing, packs, allocation, resize and deallocation                       | Track identity, lifetime, allocation failure, collection and live roots. Unboxed materialization may be deferred only with a reconstruction recipe |
| Known calls                                                                        | Compute transitive effects to a fixed point over recursive components. Start conservatively. Never infer purity from a signature                   |
| Indirect calls, host operations and semantic intrinsics                            | Assume reads, writes, allocation, throw, reentry and suspension until safely narrowed by a verified definition                                     |
| Terminators                                                                        | Preserve control, exception and return dependencies. A tail call also has the effects of its callee                                                |

## Current compatibility operations and extraction debt

The operation word of opcode 41 currently selects a compatibility operation.
This separate number space records established language behavior that still
requires extraction into frontend lowering and compatibility modules. The
following descriptions and the
[base operation definitions](https://git.waozi.xyz/ziran/ziran/src/commit/ad46fe5524a28bc1b9d9f8ddc1d057576e951293/src/zx/instructions.def)
and [runtime IDs](https://git.waozi.xyz/ziran/ziran/src/commit/ad46fe5524a28bc1b9d9f8ddc1d057576e951293/src/zx/runtime.h).
record the implementation baseline, not completed neutral-runtime conformance.
Do not relabel these operations or add hidden dispatch in place of extracting
their policy. The verifier rejects arbitrary symbol
lookups and calls outside the declared interfaces.

Each `v` is a `dyn` SSA input. `v…` denotes zero or more of them. `s` is a text
index, `name?` a text index or `none`. Results are `dyn` unless an exact result type is permitted below; the two
setters are `void`. Evaluate inputs in source order before the operation.
Keep the existing operator selectors and reject unknown IDs, flags and malformed
lists. This list describes the current semantic operation space.

| ID     | Operation                     | Operands after ID                                                          |
| ------ | ----------------------------- | -------------------------------------------------------------------------- |
| 13, 14 | `BINARY, UNARY`               | `selector v v` or `selector v`                                             |
| 17     | `CALL`                        | `v v…` for callee and arguments                                            |
| 20, 21 | `ARRAY, OBJECT`               | `v…` or repeated `s v` pairs                                               |
| 22, 23 | `GET, SET`                    | `v v` or `v v v` for object, key and optional stored value                 |
| 24     | `BUILTIN`                     | `builtinID` for a defined portable runtime primitive                       |
| 25     | `METHOD`                      | `v s v…`                                                                   |
| 66, 67 | `TRY, AWAIT`                  | `v v v` for body, catch and finally, or `v` for awaited value              |
| 70, 71 | `SPREAD_ARRAY, SPREAD_OBJECT` | Repeated `v v` or `v v v` groups using the base spread markers             |
| 72, 73 | `CALL_SPREAD, METHOD_SPREAD`  | `v` or `v s` followed by repeated `v v` groups                             |
| 74     | `GUARDED`                     | `selector callee arg…` where the callee and each argument are `dyn` values |

The current portable builtin table has 198 slots (`0..197`); reserved slots
remain rejected. Builtin `197` is the private ordered-map protocol, with two
arguments: an integer operation and a plain payload array. Both the native and
portable readers use this same table boundary. C99 reaches it through
`__zxv_mapping`; no legacy builtin mapping is accepted.

Operations `0` and `1` take `[originalFunction]` and return runtime-owned
primitive hash and equality wrappers. They specialize plain text only while
the relevant String/Object prototype methods and iterator behavior remain
ordinary; otherwise they invoke the supplied function with the original
arguments. Operation `2` takes `[owner, table, nativeMap, seenMap, get, put,
sync, keys]`, with eight text field keys. It installs private bound get/put
closures only when the current owner fields, table policy closures and native
Map operations establish the binding. Operation `3` takes
`[originalFunction, writeBoolean]` and returns a private dispatch closure.
Operation `4` takes `[owner, nativeMap, seenMap, sync]` to adopt a mirror into
an already authenticated owner. Invalid operation or payload shapes throw;
unproven adapters retain their ordinary operations.

Closure identity and runtime-private captures carry authority; guest field
names or marker values alone never authorize a native operation. Revalidate
live methods, aliases, policy functions, descriptors, map mirrors and relevant
String iteration before direct reads or stores. Preserve custom hash/equality
calls, exceptions, insertion order, foreign writes and synchronization. Keep
captures rooted through calls and stores. The protocol is shared across
frontends and providers and does not itself prove that an LLVM loop entered.

`GUARDED` evaluates the callee and arguments once, in source order. Selectors
`0..11` take the original operation label followed by two operands. Numeric
operands use add, subtract, multiply, divide, floor divide, floor modulo, equal,
unequal, less, less-or-equal, greater and greater-or-equal respectively. The
first three operations keep a numeric result up to magnitude `2^53 − 1`.
For exact integer operands they can widen into arbitrary-precision integers
and narrow again whenever the result returns to that range.
Division forms require a nonzero divisor. For two plain text values, selector `0`
concatenates their UTF-16 units. For plain dense lists, `0` concatenates
two lists and `2` repeats a list by a safe integer on either side. A nonpositive
count gives an empty list. Both create a fresh outer list, preserve each element
by reference and require a representable length and ordinary built-in behavior.
The list guard declines holes, extra properties and observable prototype hooks.
Selector `12` tests a single number
or Boolean for truth. Selector `13` reads a present dense array element at an
integer index, counting negative indices from the end, or reads an existing
Map key. Selector `14` takes a private argument array, names, positional-only
count, positional count, defaults and two rest flags. It reuses an exact
positional array when no defaults, keyword access or rest packing are needed.
Selector `15` takes receiver, key and value and stores into an existing plain
array slot or a Map, returning undefined. Selector `16` takes a plain array,
the string `append` and one element. It appends the element and returns null.
Stores and appends are effects and cannot be replayed. If a guard in `0..16` fails,
call the supplied language operation with all original arguments. This call
can throw, allocate or reenter. No user-visible effect may precede that call.

Selector `17` takes the saved `next` method as callee and a synchronous iterator
as its only argument. With the original array values method and a present,
defined element in a plain array it consumes one element and returns it.
Otherwise it returns undefined without advancing or invoking the method. The
caller then performs the full iterator step exactly once. Length is read on
every advance. Exhaustion, abrupt completion and iterator close retain their
ordinary behavior.

Selector `18` materializes a half-open integer range as a new array. It takes
an outer list callee, an inner range callee, and three arguments padded with
undefined. An absent stop means the first argument is the stop and the start
is zero. An absent step means one. Exact safe integers with a nonzero step
and a representable array length permit one allocation and a counted fill.
Otherwise invoke the inner operation on the original three arguments and
pass its result to the outer operation. Preserve exceptions and argument order.

Selectors `19..21` consume a plain array with no custom properties or
prototype. `19` takes an array and numeric initial value (undefined means
zero). Add numeric elements in order, with the same widening check as `0`.
`20` and `21` take one nonempty array of finite numbers and select the minimum
and maximum respectively. Equal values select the later operand. `22` takes
one value and returns the length of a plain array, the Unicode code point
count of a string, or the live entry count of a plain Map or Set. Count a
paired UTF-16 surrogate once and an unpaired unit once. An invalid element,
widening result or unproven layout calls the original operation once with its
original arguments.

Selector `23` uses the four argument slots and evaluation order of `18`, with
sum as the outer callee. A half-open integer progression can be summed without
iteration when every prefix fits the safe integer range. An empty range yields
zero. Otherwise invoke the range and sum operations in order as for `18`.

Selectors `24` and `25` take a Map, the string `get` and a key. `25` also
takes a default evaluated before the lookup. For a plain Map, return the
stored value when the key exists, including a stored null. On absence `24`
returns null and `25` returns the supplied default. Neither operation inserts
an entry. Call the supplied operation with the original arguments on a guard
miss, including a user-defined receiver or another method name.

Selector `26` takes a receiver, method name, zero or more arguments and a
class marker key. When the marker and method are both own function values
on a plain record, invoke the current method with the receiver and the
arguments. Read both fields after evaluating the arguments. For ordinary
text, zero-argument `lower` and `upper` use default Unicode case mapping.
`strip` removes Python whitespace from both ends. `split()` returns a fresh
list of the nonempty runs between Python whitespace characters. With one
nonempty text separator, `split` consumes nonoverlapping matches and keeps
empty fields, including a trailing empty field. For a single text argument,
`startswith` and `endswith` compare the corresponding end of the receiver.
`find` returns the first matching Unicode code point index or `-1` when
absent. On a guard miss, call the supplied operation with all operands
except the marker key.

Selector `27` takes one value. Truncate a finite number toward zero or
convert a signed or unsigned decimal string of at most 16 ASCII digits when
its magnitude is at most `2^53 − 1`. On a miss call the original integer
conversion once with that value.

Selector `28` converts one value to text. Preserve plain text, format a safe
integer in decimal or return `True`, `False` or `None` for Boolean and null
values. Byte strings, objects, other numbers and user conversions call the
original operation once with the evaluated argument.

Selector `29` takes a receiver, two to eight literal method names in call
order and a class marker key. Apply selector `26` with no extra arguments at
each step, using the previous result as the next receiver. A plain text
implementation can combine `strip`, `lower`, `upper` and a final `split`
when it preserves the case mapping, whitespace rules and fresh list identity.
Dynamic methods run exactly once in order and an exception ends the chain.

Selectors `30..34` take the operator label and two operands in the same order
as `0..11`. They compute integer AND, OR, XOR, left shift and arithmetic right
shift with infinite sign extension. The numeric path requires exact integers in
`[-(2^53-1), 2^53-1]` for both inputs and the output. It accepts shift counts
from 0 through 52. The same operations can widen and narrow exact integers
as in `0..2`. Other inputs call the original callee with the evaluated
arguments, preserving overloads, larger shifts and exceptions.

Selectors `35` and `36` take one number or Boolean. Convert to binary64 or
compute the absolute value respectively. Boolean false and true convert to
zero and one, including for selector `27`. Absolute value clears the sign of
negative zero. Other values call the supplied operation once, preserving
object methods and conversions of arbitrary precision integers.

For the function wrapper builtin, argument mode `2` supplies a fresh array
of only the rest arguments as the last private parameter. Mode `1` keeps the
strict arguments object. Mode `0` omits that private parameter.

For `BINARY`, selectors `0..5` are add, subtract, multiply, divide, remainder
and power. `6..11` are strict equal, strict unequal, less, less-or-equal,
greater and greater-or-equal. `12..17` are bitwise and, or, xor, left shift,
signed right shift and unsigned right shift. `18..20` are membership, loose
equal and loose unequal. `UNARY` selectors `0..3` are logical not, minus, plus
and bitwise complement. Preserve the [base conversion and operator behavior](https://git.waozi.xyz/ziran/ziran/src/commit/ad46fe5524a28bc1b9d9f8ddc1d057576e951293/src/zx/value.c).

Service and provider references use declared imports. Use `tail` for typed
calls. Language semantics such as Lua indexing, metamethods and multiple
results must become explicit calls into that language's C99 compatibility
module. Existing compatibility selectors and runtime implementations remain
extraction debt until that boundary is verified. The current
host ABI uses `zx.native`, `zx.service` and `zx.value-service` with version `1`
and a convention 1 signature. Services explicitly listed under `[entries.android]`
use `zx.android-service` or `zx.android-value-service` with the same ABI. Validate
these declarations on every host and require registration on Android. Other
hosts retain the ordinary unregistered service call semantics. Reject duplicate
bindings even when only their platform scopes differ. A binding carries the interface and operation
separately. Preserve their distinction when linking a standalone image.
Preserve protected-call, stack-inspection and debug behavior during adaptation.
On a dynamic call, pack arguments once for convention 1. For convention 0,
apply the public signature adapter and check the resulting argument types.
The adapter maps a void result to undefined and boxes a typed result exactly
once. A failed argument or result check throws at the call. Invalid pack
operands throw at extraction. A primitive capable of calling user code is an effect boundary even when its
name appears to describe a read. Unrecognized primitives fail verification.

## Verification and errors

1. Validate framing, revision, features, padding and exact end of input. Decode with checked bounds, including nested counts. Distinguish an implementation resource limit from malformed input.
2. Resolve tables, ownership, initializers, entries, signatures, imports and locations. Reject dangling indices, duplicate identities, illegal globals, missing providers or incompatible ABI before executing user code.
3. Build predecessor sets, check terminators and reachability, compute dominance, then check all inputs, edges, results, captures and immediate ranges. Derive effects from operations. Treat calls, possible user code, suspension and unknown aliases conservatively. Revalidate proofs after transformation.
4. Report category (`format`, `version`, `limit`, `link`, `type`, `control`, `capability`, `execution`), byte offset and available module, function, block, instruction and source location. Never execute partial input or publish a partial linked artifact.

One machine-readable operation schema must generate encoder, decoder, verifier,
inspector and backend dispatch metadata. A change to an existing encoding or
meaning requires a new revision. Keep target-specific optimizations outside
this schema. Review a format change against native and web consumers together.

## Exact intrinsic result types

A successful array or object creation has the exact `array` or `object` tag.
The `UNARY` semantic intrinsic produces `bool` for selector 0 and `f64` for
selector 2. Numeric normalization still evaluates its operand, performs the
specified coercion and may throw. These facts belong to immutable SSA values.
A boxed value retains its proven source type; a dynamic block parameter does
not inherit a proof from one incoming edge.

The encoder and shared C reader use the same result-type table. The reader
checks intrinsic arity, selectors, operands, dominance and direct-call
signatures before accepting an unbox justified by these facts. Allocation,
coercion and parameter checks retain their normal effects. No opcode or
instruction framing changes are required.

## Reference vector

This 132-byte library has one module `m`. Its only function is a zero-argument initializer that returns void. The `52 00 00 00` instruction needs no operands. The four bytes that follow are the empty resource count.

```hex
5a583031 01000000 84000000 00000000
01000000 01000000 6d000000
00000000
01000000 00000000 00000000 00000000
00000000
01000000 00000000 00000000 00000000 00000000 00000000
01000000 00000000 00000000 00000000 00000000 01000000
00000000 01000000 52000000
00000000
00000000 ffffffff ffffffff
00000000
```

To inspect the program, run `./ziran inspect library.zx --graph`. Changing `52000000` to `5200ffff` makes the following zero resource count appear to be an extended operand count. Both readers must reject this noncanonical length.

For a function `(i32, i32) → i32`, entry parameters are values 0 and 1. This
complete block body includes parameter and instruction counts, defines value
2 with `add` and returns it. `0xffffffff + 2` returns `1`.

```hex
02000000 04000000 04000000 02000000
0c040200 00000000 01000000
52000100 02000000
```

Changing the last word to `03000000` must fail the definition check. Changing
the add header to `0c070200` must fail type checking. A trailing word, nonzero
text padding or an out-of-range initializer must fail before startup.
