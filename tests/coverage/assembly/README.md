# x86 instruction coverage

Run from the SDK root with `uv` and a C99 compiler.

```sh
uv run --no-project --with iced-x86==1.21.0 --with pyelftools==0.32 python -B tests/coverage/assembly/run.py
```

`--inventory-only` counts all real instruction forms per mode without running the assembler. `--require-complete` returns failure if any form fails or lacks evidence. Each case assembles a single source instruction in a fresh process. Use `.code16` and `.code32` for the corresponding instruction modes within the ELF64 container. Rejection of a mode directive is a failed build for the dependent case. This is independent of the ability to emit 32-bit ELF files. An error or changed decoded instruction fails the case. Malformed objects, compiler crashes, timeouts and changed upstream vectors stop the measurement. Multiple valid encodings can express the same operation. The comparison requires the specific opcode form and operands.

The inventory uses `OpCodeInfo` and test vectors from [iced 1.21.0](https://github.com/icedland/iced/tree/v1.21.0/src/UnitTests/Intel) (MIT, copyright 2018–present iced project and contributors). The pinned decoder supplies input examples and independently reads the ELF text with the same processor options (including KNC, AMD and MPX). Cases that disable invalid-encoding checks are excluded. Within the preferred decoder mode, a memory operand takes priority so that otherwise ambiguous register-to-register instructions distinguish the two ModRM directions. Ties use the shortest vector. EVEX and MVEX cases request `{evex}` or `{mvex}` to distinguish overlapping spellings. MVEX comparisons spell out their immediate predicate. The distinct KNC operations that iced formats as `undoc` use `vundoc_` followed by the lowercase opcode suffix after `_512_` in the iced Code identifier. The encoder supplies exact byte references for the remaining forms, including x87 mnemonics that decode as WAIT and a second instruction, early POP CS, and the MONTMUL address widths without decoder vectors. No instruction is executed. Newer ISA extensions and combinations of prefixes and operands beyond those samples are outside this measurement.
