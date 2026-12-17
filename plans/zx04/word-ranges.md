# Shared integer proofs

The [ZX04](../zx/image.md) optimizer runs before the image is serialized. C99,
TypeScript, JavaScript, Lua, Python and Java feed the same graph; target
emitters consume its verified operations. Optimizations belong to this shared
path whenever they preserve the source language semantics.

```text
frontend values → Number and range facts → all-predecessor proof
                                                  │
                         remove redundant conversion or retain it
                                                  │
                                     serialize verified ZX04
```

## Numbers, words and coercions

[Word facts](../../src/compiler/word_range.h) distinguish Number, signed and
unsigned representability, constants and possible set bits. Values in
`[0, INT32_MAX]` may have both signed and unsigned proofs. Negative zero is
not a canonical integer. A possible bit means it may be set, not that it is.

A conversion can disappear only when it cannot change the value, invoke user
code or throw. Unknown inputs retain their required conversion. BigInt must
retain its own arithmetic and mixed-type exception behavior. A successful
Number bitwise operation can establish a Number result; an unexecuted or
unknown operation cannot establish that proof.

## Control flow and storage

[Flow analysis](../../src/compiler/word_flow.h) intersects facts across every
reachable predecessor, including loop backedges. Immutable graph values own
their facts. Reused registers, debug locals and new block parameters must not
inherit an unrelated predecessor value or SSA identifier. A raw word edge
requires all predecessors to provide the correct word value. Range knowledge
alone is weaker than a materialized raw word.

Pointers remain block handles plus byte offsets. Tagged C storage and
homogeneous typed storage have different representations. Neither an arbitrary
object nor a pointer alone proves bounds, ownership, element kind or lifetime.
Retain checks before reads and writes and revalidate after calls that can
replace, detach or resize storage. Aliases and callbacks must observe writes.

## Verification and remaining work

Use existing coercion, boundary, BigInt, callback, debug and collection suites.
Compare reopened images across portable, browser and native execution, then
verify another consumer with unchanged resource budgets. Keep compile cost,
image size and execution timing separate. A smaller image does not by itself
establish a speedup.

The [current reports](migration.md) retain the measured performance gaps. Further
range propagation, storage specialization and browser numeric linking remain
subject to these gates. Candidate results do not update older captures.
