# x86 instruction coverage

Run from the SDK root with `uv` and a C99 compiler.

```sh
uv run --no-project --with iced-x86==1.21.0 --with pyelftools==0.32 python -B tests/coverage/assembly/run.py
```

`--inventory-only` counts all real instruction forms per mode without running the assembler. `--require-complete` returns failure if any form fails or lacks evidence. Only x86-64 currently has an assembler probe. Each case assembles a single instruction in a fresh process. An error or changed decoded instruction fails the case. Malformed objects, compiler crashes, timeouts and changed upstream vectors stop the measurement. Multiple valid encodings can express the same operation. The comparison requires the specific opcode form and operands.

The inventory uses `OpCodeInfo` and test vectors from [iced 1.21.0](https://github.com/icedland/iced/tree/v1.21.0/src/UnitTests/Intel) (MIT, copyright 2018–present iced project and contributors). The pinned decoder supplies input examples and independently reads the ELF text. No instruction is executed. Newer ISA extensions and combinations of prefixes and operands beyond those samples are outside this measurement.
