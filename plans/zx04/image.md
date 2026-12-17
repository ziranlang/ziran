# ZX04 portable image

ZX04 keeps the [typed graph, operation IDs, validation rules and table order of ZX03](../zx03/image.md). It changes instruction framing to reduce the size of downloaded programs. A decoder must reject earlier images. Rebuild from source before deploying to a ZX04 host.

## Encoding

The first 16 bytes are ASCII `ZX04`, little-endian revision `4`, the total byte length as a little-endian u32, and a zero u32 for required features. The instruction vector in each block still begins with the instruction count. Every instruction starts with one little-endian u32.

| Bits | Meaning |
| --- | --- |
| 0–7 | Opcode |
| 8–15 | Result type, including zero for void |
| 16–31 | Number of operand words, or `0xffff` for an extended count |

An extended count occupies the next u32 and must be at least 65,535. Exactly that many little-endian u32 operands follow the header and any extension. Nested vectors, including branch arguments, retain their own counts. Check the entire operand span before reading or allocating it. Reject noncanonical extensions, unknown operations, unsupported types and incorrect operand signatures. Implicit SSA IDs, scope, effects and control flow are unchanged. A block needs at least 12 bytes and a function at least 32 bytes.

For example, `text.const` with text pool index 7 is now `0x00010902 0x00000007`. A revision 3 reader would treat the first word as an unknown opcode. Replacing the magic and revision alone cannot convert an old program. Native code and profiles are keyed to the new image bytes.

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
5a583034 04000000 84000000 00000000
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
