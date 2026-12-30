# Assemblium CSS hex decoder

Run from the Ziran root on Linux x86-64 with Python 3.10+, NASM, Clang,
GNU `size`, the SDK build dependencies and access to raw.githubusercontent.com.

```sh
python3 tests/benchmarks/assemblium/run.py
```

Use `--baseline` to run only the NASM and saved-image native comparison.
The full run also exports the timed `.zx` with `./ziran build IMAGE.zx
--target asm -o OUTPUT.s` and reassembles it with `clang -c`. Export or
assembly failure fails the run. Temporary inputs and outputs are removed.

The script streams [Assemblium's CSS parser](https://github.com/abedelez/assemblium/blob/67c98aa08a0b9a313a447895b96bc55201c1e301/src/dom/css.asm),
checks the entire file against the pinned SHA-256 in `run.py` and extracts
`hex_nibble`. NASM gets the original routine. The portable Intel input uses
numeric equivalents for character expressions and GNU section and symbol
directives. Both use the same caller. The portable source is deleted before
building from the saved image.

An untimed program writes one result byte for each input from 0 to 255.
Python checks both streams against the hex alphabet, with 255 for invalid
input. The timed program repeats this sweep 16,384 times, folding every
32-bit return into a rolling checksum. Every process must exit successfully
and emit the expected four bytes. Each executable gets one warm-up and 11
measured launches in alternating order. Medians include startup, the loop,
checksum output and shutdown. This measures one browser routine in isolation.

Sizes sum `.text` and `.text.*` in bytes. Compare `original.o` with `app.o`
for code before host linking, including the caller and any generated helpers.
`measure-cc` records the SDK object's sections at link time and forwards the
command to `CC` (default `cc`). The `nasm` and `native` executable sizes
include startup and linked runtime code. `output.o` measures the Clang
reassembly separately.
