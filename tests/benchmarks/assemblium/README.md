# Assemblium CSS hex decoder

Run from the Ziran root on Linux x86-64 with Python 3.10+, NASM, Clang,
GNU `size`, the SDK build dependencies and access to raw.githubusercontent.com.

```sh
python3 tests/benchmarks/assemblium/run.py
```

Use `--baseline` to run only the NASM and saved-image native comparison.
The full run also exports each `.zx` with `./ziran zx2asm IMAGE.zx -o OUTPUT.s`,
reassembles it with `clang -c` and links the object with the same runtime and
host providers. Both checks run on that executable too. Temporary inputs and outputs are removed.

The script streams [Assemblium's CSS parser](https://github.com/abedelez/assemblium/blob/67c98aa08a0b9a313a447895b96bc55201c1e301/src/dom/css.asm),
checks the entire file against the pinned SHA-256 in `run.py` and extracts
`hex_nibble`. NASM gets the original routine. The portable Intel input uses
numeric equivalents for character expressions and GNU section and symbol
directives. All builds use the same caller. The portable source is deleted before
building from the saved image.

An untimed program writes one result byte for each input from 0 to 255.
Python checks all streams against the hex alphabet, with 255 for invalid
input. The timed program repeats this sweep 16,384 times, folding every
32-bit return into a rolling checksum. Every process must exit successfully
and emit the expected four bytes. Each executable gets one warm-up and 11
measured launches in alternating order. Medians include startup, the loop,
checksum output and shutdown. This measures one browser routine in isolation.

Sizes sum `.text` and `.text.*` in bytes. Compare `original.o` with `app.o`
for code before host linking, including the caller and any generated helpers.
`measure-cc` records the SDK object’s sections at link time and invokes
`CC` (default `cc`) once per object with identical host inputs. The `nasm` and `native` executable sizes
include startup and linked runtime code. `output.o` measures the Clang
reassembly separately.

## Measured on Linux x86-64

The saved Assemblium workload exposed two branches for a single `jbe`.
Comparing the original operands for equality and combining carry and zero as
bits lets LLVM emit one range comparison. The listing dropped from 51 to 35
`cmp` instructions across its generated functions. Application `.text` fell
from 3,845 to 3,829 bytes. The original NASM object used 135 bytes. The ZX
object also contains generated function entry points and runtime helpers.

In an interleaved run of the same input with 11 samples per executable,
NASM took 6.451 ms, the original ZX native build took 6.610 ms and the
[optimized build](https://git.waozi.xyz/ziran/asm/commit/f35bd890605105da0a78b7415eae222c36ed6f84)
took 5.471 ms. That is a 17.2% reduction in median time for this workload.

A separate full run measured 6.863 ms for NASM, 5.785 ms for ZX native and
6.290 ms for the reassembled listing. Both ZX objects had 3,829 bytes of
executable sections. All three executables matched the 256 byte results and
returned checksum `3d8e4000` for 4,194,304 calls. These short process timings
vary with system load and do not measure the whole browser.
