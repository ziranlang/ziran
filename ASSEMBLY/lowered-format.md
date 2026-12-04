# Lowered instruction binary format

Status: foundational codec for steps 02 and 05. This is not the ZX container
revision from step 05, does not wrap checked `.zir`, and is not an installed
execution format by itself.

The implementation is
[`cmd/compiler/runtime/exec_serial.zi`](../cmd/compiler/runtime/exec_serial.zi). It serializes
the complete current `LirProgram` record with explicit fields. It never copies
a C struct, stores a host pointer, depends on host alignment, or uses native
integer byte order.

## Public API and ownership

The exported Ziran API is:

```zi
LirWrite(program: LirProgram, output: []u8) -> LirCodecResult
LirRead(owner: *LirReadOwner, input: string, limits: LirLimits) -> LirCodecResult
LirReadProgram(owner: *LirReadOwner) -> LirProgram
LirReadFree(owner: *LirReadOwner)
```

Normal generated-module naming applies. C consumers see the
`exec_serial_` prefix; Go and portable callers use the generated module
API rather than a separate ABI shim.

`LirWrite(program, [])` validates the program and returns the exact required
`size`. A nonempty output shorter than that size returns `Output`, reports the
same size, and changes no byte. A sufficient output receives exactly `size`
bytes; any suffix beyond that size is unchanged. The writer traverses every
table in stored ID order, so the same program produces the same bytes.

`LirReadOwner` must start zero-initialized (ordinary Ziran locals do). `LirRead`
first releases any preceding value, makes three bounded passes (shape, copied
data, then borrowed views), and calls `LirVerify` before reporting success. It
copies all strings and constant byte arrays. The input may therefore be changed
or released as soon as the call returns. On any failure the owner is empty.

`LirReadProgram` returns a borrowed program. Every table, nested slice and
string in it expires at the next `LirRead` or `LirReadFree` on that owner.
Consume those views first. Empty and repeated frees are harmless. The owner
must not be moved or resized while a program view is live, and input to a new
read must not alias the owner's preceding storage.

These rules use ordinary Ziran slices and owned vectors, so they apply to C,
Go, and engine reads without a host-only allocator or garbage-collected
lifetime exception.

## Integer and sequence encodings

Every integer is little-endian and has the width named below:

- `u8`, `u32`, `u64`: unsigned 8-, 32-, and 64-bit values.
- `s32`, `s64`: the two's-complement bit pattern written as `u32` or `u64`.
- `string` and byte slice: `u64 byte_count`, followed by exactly those bytes.
- ID/type/value list: `u32 count`, followed by `count` `s32` elements.
- record/table count: `u32 count`.

Strings and byte slices are binary. Embedded NUL is never a terminator. The
current `LirVerify` policy still rejects NUL in module, source, global and
function names; such a file reaches verification as binary data and returns
`Verify`, rather than being truncated by the codec.

Counts are limited to `INT32_MAX`, because lowered IDs are signed 32-bit
values. The whole encoded file and the default decoded-storage budget are at
most 256 MiB. Caller-supplied `LirLimits` independently bound types, functions,
blocks, values, instructions, decoded storage and graph work. All additions,
multiplications, offsets and lengths are checked before allocation or slicing.

## Header and section directory

The fixed header is 64 bytes:

| Offset | Field | Required value |
|---:|---|---|
| 0 | `u32 magic` | `0x52494c5a` (`ZLIR`) |
| 4 | `u32 format_version` | `3` |
| 8 | `u32 lir_schema_version` | current `LirVersion` |
| 12 | `u32 header_size` | `64` |
| 16 | `u64 required_features` | bit 0 (`base`) only |
| 24 | `u64 flags` | `0` |
| 32 | `u32 section_count` | `1` or `2` |
| 36 | `u32 reserved` | `0` |
| 40 | `u64 total_size` | exact input byte count |
| 48 | `u64 directory_offset` | `64` |
| 56 | `u64 reserved` | `0` |

Each directory entry is 24 bytes:

```text
u32 kind
u32 flags
u64 offset
u64 size
```

Entry 0 is always kind 1 (`core`) with flag bit 0 (`required`). Entry 1, when
present, is kind 2 (`debug`) with flags zero. Directory and section order are
canonical. The core begins immediately after the directory, debug immediately
after core, and the final section ends at `total_size`. Gaps, overlaps, unknown
sections, unknown flags, nonzero reserved fields, truncation and trailing bytes
are rejected. Unknown required-feature bits are rejected before any table
allocation.

Debug is present exactly when the program contains at least one source or
origin. It is omitted when both tables are empty. A consumer that strips debug
must also clear every function/instruction origin to `LirNoId` before producing
a new verified file.

## Core section

Fields occur exactly in this order:

```text
s32 program.version
s32 program.entry

u32 module_count
repeat module_count:
    string module

u32 type_count
repeat type_count:
    u32 kind
    s32 bits
    u32 flags             # bit 0 signed, bit 1 native_width
    s32 element
    s64 count
    s32 result
    u32 calling           # procedure-type calling form: 0 portable, 1 C;
                          # decoder rejects values beyond host
    list<s32> fields
    list<s32> parameters

u32 constant_count
repeat constant_count:
    s32 type
    u64 bits
    bytes data

u32 global_count
repeat global_count:
    s32 module
    string name
    s32 type
    s32 constant
    u32 flags             # bit 0 writable

u32 function_count
repeat function_count:
    s32 module
    string name
    list<s32> parameters
    s32 result
    u32 calling
    u32 flags             # bits 0 external, 1 variadic, 2 checked instruction flags,
                          # 3 assembly records, 4 assembly required, 5 local assembly gate,
                          # 6 foreign linkage strings follow, 7 foreign data
    if flags & 64:
        string foreign_library    # authored #system_library target, e.g. libc
        string foreign_symbol     # declared C symbol for that target
    if flags & 8:
        u32 variant_count # 1 through 30
        repeat variant_count:
            string architecture
            string os
            string abi
            u64 cpu_features
            string template
            string clobbers
            u32 flags     # bit 0 volatile
            s32 output_count
            u32 operand_count
            repeat operand_count:
                string alias
                string constraint
    list<s32> values
    u32 block_count
    repeat block_count:
        list<s32> parameters
        u32 instruction_count
        repeat instruction_count:
            u32 op
            s32 result
            list<s32> operands
            u32 edge_count
            repeat edge_count:
                s32 block
                list<s32> arguments
            u64 immediate
            s32 symbol
            u32 alignment
            s32 effect
            s32 origin
            if function.flags & 4:
                u32 flags # bit 0 checked
    s32 entry
    s32 origin
```

This covers every current schema field, including currently verifier-gated
types, constants, calling forms and opcodes. The decoder preserves their bytes
and field values, then lets the authoritative verifier accept or reject the
result. Enum values beyond the current declared range and flag bits outside
the masks above are noncanonical format errors before verification.

LIR schema 8 retains the per-type `calling` field and the function
foreign-string block. A calling other than portable is valid only for
`Function` types: the verifier accepts portable and C procedure signatures as
values and rejects any other nonportable type calling. An external bodiless
function with calling C is a native foreign import: the flag-6 strings name
its authored `#system_library` target and declared C symbol, and the variadic
flag may be set. Such a function declares only its fixed parameter prefix;
the trailing `..any` source argument is not a parameter. The source lowerer
specializes each used variadic signature into a fixed native import carrying
all actual parameter types, after C default promotions (`float32` to
`float64`, booleans and narrow integers to `s32`). Calls retain every actual
argument, including those passed on the stack.

Function flag bit 7 marks a foreign data read, with its native library and
symbol in the same linkage strings. It is an external C entry with no
parameters and a scalar or pointer result, rather than an executable body.
Readers require schema 8; older payload schemas are rejected.

## Value storage layout

Schema 8 uses the ordinary 64-bit Ziran data model for stored records.
Each field begins at the next multiple of its type's alignment. The record's
alignment is the largest field alignment, and its size includes tail padding
to that alignment. Integer and floating-point scalar alignment equals their
byte width; booleans align to one byte, and pointers and procedure values
occupy eight bytes with alignment eight. Arrays retain their element's
alignment and use the complete element size, including its tail padding,
as their stride.

For example, `{tag: u8; value: s64}` has offsets 0 and 8, alignment 8 and size
16. Engine memory operations, native instructions and C interoperation use
these same offsets. The instruction codec still writes explicit fields in
little-endian order; it does not serialize compiler C structs. Earlier packed
record payloads and native cache images are rejected and must be rebuilt.

## Assembly records

The enclosing function supplies the shared signature. Named operands are
ordered by scalar result or flat result fields, then by parameter. Slice
inputs expose their data pointer. Procedure-valued inputs keep their checked
signature, and any referenced procedure or global address reaches the
template through a verified operand and the ordinary native relocation path.
The native assembler resolves template-local branches and supported data
references against labels in that template.

The order of records establishes priority. An empty OS and ABI matches any
supported OS/ABI for the architecture. Explicit pairs restrict it further.
Feature bits use `TargetFeatureBit` and must belong to the named architecture.
The verifier rejects shadowing by an earlier covering record, out-of-bounds
metadata, inconsistent signatures and invalid operands. Native code generation
also checks the selected template, its instructions and their register and
address encodings. The portable instructions remain in the same function by
default. Bit 4 declares a target-only function. Bit 5 instead identifies a
local assembly helper whose last result is a Boolean selection flag. For each
logical operand that uses `m` in any constraint column of any variant, the
helper signature has one trailing pointer to that operand's type. These
pointers follow operand order after the ordinary input parameters. A selected
x86-64 memory operand uses this address in the caller's live storage, including
when it aliases a pointer passed in another operand.

## Checked array value operations

LIR schema 3 extends `extract` and `insert` with dynamic fixed-array indices.
Their existing immediate-index forms remain: `extract` takes one aggregate
operand, and `insert` takes an aggregate followed by the replacement value.
The member ordinal is in `immediate`.

Dynamic `extract` takes an array and an integer index. Dynamic `insert` takes
an array, a replacement element and an integer index. Their `immediate` is zero.
The verifier requires an actual array type, a fixed integer index and an exact
element/result type match; a record cannot use either dynamic form.

Execution rejects negative signed indices and indices greater than or equal
to the count, including zero-sized elements and zero-length arrays. Narrow
signed values are interpreted at their declared width. An accepted index
selects the element interval at its aligned stride; extraction copies that element, and
insertion copies the array before replacing the selected interval. Array
values retain value semantics.

Dynamic operations can trap even when their result is unused. Optimization
must retain that check and its source/effect ordering. Source lowering captures
every destination index and checks it before evaluating the right-hand side.
The native encoder performs a bounds check followed by direct indexed frame
addressing rather than an element-by-element dispatch scan.

## Debug section

```text
u32 source_count
repeat source_count:
    string source

u32 origin_count
repeat origin_count:
    s32 file
    s32 line
    s32 column
    s32 end_line
    s32 end_column
    s64 begin
    s64 end
    s32 parent
```

Source strings are copied like all other strings. Origin parent chains and
file references are checked by `LirVerify`; hostile depth is handled by its
bounded iterative validation.

LIR schema version 3 retains the checked source end-line/end-column coordinates
introduced in schema 2.
Coordinates are one-based; `end_line = end_column = 0` explicitly means the
end position is unavailable. A known end cannot precede the start. Byte offsets
are either an ordered nonnegative pair or `begin = end = -1` when unavailable.
The source/saved-IR adapter preserves the checked graph's line/column positions
and emits unknown byte offsets: that graph does not contain byte coordinates.
It never rereads source text to invent offsets. Format framing remains version
1, but readers reject previous LIR schemas with `Version`; rebuild `.zx`
artifacts rather than mixing different instruction or debug contracts.

## Validation and error boundary

Framing errors are reported as `LirCodecProblem`: magic/version/feature,
flags/field/section, overlap, truncation/trailing, count/limit/allocation,
short output, or invalid owner. A structurally decoded program that fails the
lowered verifier returns `Verify` and the complete `LirDiagnostic`.

The reader does not trust producer flags, a previous successful check, or
optional debug data. It constructs no executable program until the full file
is canonical, all caller limits hold, all owned storage is complete, and
`LirVerify` succeeds. Re-encoding a successful decode is byte-exact.

## Heap blocks

`resize(pointer: *T, old_count, new_count) -> *T` is the one heap instruction.
Its number follows `unreachable`, so every earlier instruction keeps its
encoding. `T` is any sized value type a checked view may hold; both counts are
integers and the result has the pointer's type. A null pointer with
`old_count` 0 allocates, `new_count` 0 frees and gives null, and any other
call gives a block that keeps the first `min(old_count, new_count)` elements
and zero-fills the rest. When the engine cannot hold the request, the result
is null and the old block stays valid. Only a block's own base pointer, with
its exact element count, may be resized or freed. The instruction is effectful
and produces a value, so optimization keeps it and its order.

Address `bitcast` round-trips pointer and procedure addresses through 64-bit
integers. Pointer byte offsets remain byte offsets in that integer representation. Source pointer reinterpretation, address
arithmetic through `usize` and owned callback environment erasure use this
operation. A checked pointer keeps its allocation identity and generation;
reinterpreting it does not extend its bounds or revive expired storage. The
instruction engine also retains the allocation's element type when checking
accesses.

## Current boundary

- The enclosing ZX container supplies imports, exports, capability/link tables,
  assets and executable content identity.
- It does not execute instructions. The portable engine is step 04.
- It accepts exactly the current verifier's semantic subset. In particular,
  verifier-gated schema fields remain explicitly encoded but cannot become an
  executable decoded program until verifier semantics exist.
- Bodiless functions with calling `C` carry native foreign linkage only; they
  bind through the enclosing ZX host interface and never become portable
  capabilities.
- Readers require the current format and schema versions.

Run the source/saved-IR C, Go and VM regression with:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY build-queue -- \
    sh tests/lowered_serial.sh build/bin/ziran
```
