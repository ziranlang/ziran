# Native compilation with LLVM

The current compiler reads verified [ZX01](../zx/image.md) images and emits LLVM IR.
Clang produces machine code. `emit-native` is the only native lowering command;
the custom machine-code backend and `zx2c` are retired.

```text
source → shared typed optimizer → ZX01 → verify → LLVM IR → Clang → native code
                                  │
                                  └→ portable or browser execution
```

```sh
./ziran build examples/greetings/main.ts -o build/greetings.zx
./ziran emit-native build/greetings.zx -o /tmp/greetings.ll
./ziran build build/greetings.zx --target native -o build/greetings
build/greetings
```

`emit-native` also accepts stdin and `--functions-only`. `ZIRAN_CLANG` selects
the compiler for native builds. Android uses NDK Clang. Windows uses Clang for
the application object and MinGW for the host and final link. A successful
cross-link does not establish physical-device execution.

## Shared graph and native lowering

The [shared optimizer](word-ranges.md) removes proven redundant work before
serialization. [LLVM lowering](../../src/compiler/llvm.c) consumes the verified
graph, emits control flow and direct operations where their semantics are
known, and calls the [fixed runtime](../../src/zx/compiled.c) for dynamic work.
The portable executor and native emitter share instruction definitions.

Native control-flow analysis intersects numeric, boolean and word-range facts
across reachable predecessors and loop backedges. Registers remain in the
frame: LLVM temporaries, borrowed pointers and literal values do not cross
edges merely because a type proof survives. Mutable globals and captured
cells remain unknown. Debug scopes retain their observable behavior.

Proven 32-bit sums and differences use safe wider intermediates. Dynamic
conversions, BigInt behavior, callbacks, exceptions, collection roots and
effects remain observable. Successful compilation does not imply that all
work became unboxed machine instructions.

## Compilation cost and guest execution

The current emitter bounds expensive LLVM optimization by decoded body size.
Bodies from 8,192 through 16,384 instructions use `optsize`; larger bodies use
`optnone`. These policies bound compiler work, not supported image versions.
They do not make large dynamic bodies as fast as equivalent direct Wasm.

Native packages bind linked functions to the exact image digest. An explicit
selection profile may choose a smaller compilation set. Report entered app
and module bodies and interpreted versus compiled entries separately from
host or provider work. See [downloaded guests](adaptive-guest.md) for current
portable startup and optional native promotion checks.

## Current evidence

The [current measurement summary](migration.md) links frozen Shovey, cleverWASM
and WASM-4 inputs, samples and limitations. The [report index](suites/run-status.json)
identifies the exact files and hashes. Linux LLVM gains do not establish
browser or Android performance. The [acceptance criteria](acceptance.md)
require correctness, executed-tier evidence and application speed separately.
