# C99 and TSX token spelling costs

On Omega, both lexers spent less CPU time per token and allocated fewer bytes in the source arena. The changes in compiler `777a8af` reuse punctuation, retain scanned lengths and reuse common C names. The C name lookup adapts the idea of [Clang's preloaded keywords](https://clang.llvm.org/doxygen/IdentifierTable_8cpp_source.html) to a bounded per-file table.

## Scope

Each measurement runs `c99_lex` or `lex_next` over one source already in memory, with a fresh frontend and arena on every pass. The TSX samples use the standalone scanner. The parser normally directs scanning of JSX text, so the separate full builds below also cover JSX. The measurements include token storage and cleanup. They exclude file reads, parsing, type checking, lowering, linking and image writing. Other jobs used the machine during these measurements.

I built both lexers with GCC 14.2 and Clang 19.1.7 using `-std=gnu11 -O2 -DZIRAN_NATIVE`. The baseline lexer blobs were `6cc262b` and `7bbf422`. The timed candidate preceded final formatting and a compile-time assertion about table capacity. For each input an untimed pass checked a digest of token kinds, lengths, spellings and byte positions. All four variants agreed. Each of seven trials measured process CPU time over `1 + floor(1800000 / source_bytes)` passes. The variant order reversed on alternate trials. The table gives median nanoseconds per token. The final column gives aligned source arena bytes per pass before and after. It excludes the C token array, the new 6 KiB stack table on this host, allocator overhead and unused arena capacity.

| Input | GCC before | GCC after | Clang before | Clang after | Arena bytes |
|---|---:|---:|---:|---:|---:|
| `modules/gnumeric/gnumeric.c` | 31.34 | 25.20 | 31.12 | 21.06 | 495680 → 169040 |
| `modules/react/react.c` | 27.64 | 21.91 | 26.87 | 15.78 | 113440 → 38992 |
| `modules/formula/functions/distributions.c` | 25.57 | 21.24 | 24.79 | 15.25 | 225376 → 68880 |
| `modules/csv/csv.c` | 22.97 | 18.35 | 22.53 | 16.57 | 57136 → 17872 |
| `examples/material-gallery/inputs.tsx` | 35.05 | 32.52 | 33.33 | 31.50 | 27952 → 12992 |
| `examples/material-gallery/navigation.tsx` | 34.98 | 31.94 | 33.14 | 29.87 | 25952 → 10992 |
| `examples/react/main.tsx` | 35.27 | 30.20 | 31.67 | 27.45 | 10352 → 5248 |
| `examples/trails/main.tsx` | 34.91 | 31.77 | 34.28 | 27.55 | 21984 → 11296 |

## Image compatibility

The existing SDK compiler and the rebuilt compiler emitted byte-identical ZX images for the C99 frontend fixture, CSV, Gnumeric Workbook, Hello World TSX, Account Forms, React, Trails and Material UI. Concurrent changes elsewhere in the compiler prevent attributing any end-to-end timing to this patch. The lexer-only data does not establish a preferred compiler for the entire toolchain.

Run `python3 src/compiler/frontends/c99/tests/sdk/test_header_reuse.py` from the SDK root to check collisions, repeated names, escapes, numeric separators, BigInts, shared punctuation and header behavior.
