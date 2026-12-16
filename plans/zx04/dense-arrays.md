# ZX04 native array indexing

C99 word access walks arrays for the pointer, block and data slots. The
[LLVM emitter](../../src/compiler/llvm.c) now checks numeric indices against
live storage at each access. It copies a complete value only for an exact,
in-range index on an ordinary array with no side record and a non-void slot.
Other cases use the original operation, including holes, accessors, growth
and errors. The same lowering serves AOT and individual guest bodies.

## Linux x86-64 measurements on 16 December 2026

Each comparison used one image per workload, the same runner and Clang 19
at `-O2`. Fresh processes alternated order on CPU 31. Times are medians of
process medians in milliseconds. The two rows are separate paired runs.

| LLVM change | Pairs | 32 KiB memscan | Sieve (50,000) |
| --- | ---: | ---: | ---: |
| `42d17892d` to `5c61658de` | 4 | 3.013 → 2.038 | 23.391 → 16.047 |
| `5c61658de` to guarded indexing | 6 | 2.041 → 0.989 (−51.5%) | 16.337 → 8.988 (−45.0%) |

The [original diagnostic](migration.md#native-word-operations) was rebuilt
from the pinned Wasm fixture after a restart. Its image hash changed. This
comparison covers only the two ZX04 workloads. Each process discarded three
warmups and timed 240 memscan or five sieve calls. Every result matched
1,830,324,660 or 5,133 respectively. Separate profiles showed compiled entry
into 13 of 15 linked bodies per image, including all 243 or eight calls to
guest function 7, with zero interpreted entries. Native host work is separate.

In untimed instrumented runs, generic reads and writes per memscan call fell
from 147,456 and 16,384 to zero. The body still made 32,768 global reads,
49,155 line updates and 16,384 backedge calls. Sieve eliminated 1,109,634
reads and 143,274 writes. The memscan shared object grew from 80,728 to
88,920 bytes and sieve from 84,824 to 88,920 bytes.

The C99 word/byte alias test matched portable ZX and native C99. JavaScript
checks matched portable ZX for growth, shrinkage, inherited holes, frozen
slots, accessors, typed views and non-integer keys. Null access preserved
the error and stack trace.

| Shared input | SHA-256 |
| --- | --- |
| Memscan image | `3381d2e709258cd524dcc4d4216c76a5f622e175447d8105e0907b10ed07ba68` |
| Sieve image | `272dd1155a6e42b3a02d6f34f7f8970499e1126423b9c1fa71cb3e64ce09c6bb` |
| Runner | `10039d9e04a53c25bc9f080063e8b65ee7bca242a5682b2245e48ef5e76ae920` |
