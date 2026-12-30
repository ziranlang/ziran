# Assemblium browser benchmarks

Run from the Ziran root on Linux x86-64 with Python 3.10+, NASM, Clang,
GNU `size`, the SDK build dependencies and access to raw.githubusercontent.com.

```sh
python3 tests/benchmarks/assemblium/run.py
```

Use `--baseline` to run only the NASM and saved-image native comparison.
The full run also exports each `.zx` with `./ziran build IMAGE.zx --target asm -o OUTPUT.s`,
reassembles it with `clang -c` and links the object with the same runtime and
host providers. Both checks run on that executable too. Temporary inputs and outputs are removed.

Use `--case css`, `--case base64`, `--case framebuffer` or `--case png` to
select a routine. Repeat the option to select several. The default runs all four.

The script streams [pinned Assemblium sources](https://github.com/abedelez/assemblium/tree/67c98aa08a0b9a313a447895b96bc55201c1e301/src)
and checks each complete file against `sources.py` before using a routine.
NASM gets the original body. Portable Intel input uses numeric character
expressions and GNU section and symbol directives. For `_png_bitrev`, the
portable input expands `adc edx, 0` into `setc`, zero extension and addition
using an unused register. The next `dec` supplies the loop condition. Both
paths use the same caller. The portable source is deleted before native builds.

Untimed programs check all 32 result bits against Python for every input
byte to `hex_nibble`, `_b64_val` and `_fb_byte_to_cp`. The PNG encoder check
covers every nine-bit input at each upstream code width (5, 7, 8 and 9).
The timed callers fold all returns into a 32-bit checksum. A sentinel above
the sum lets four output bytes share one call site. This reduced the CSS
caller plus decoder from 135 to 121 NASM bytes and 3,829 to 3,643 ZX native
bytes locally. The decoder itself is unchanged.

After one warm-up, 11 paired rounds rotate executable order and alternate
short and long runs. Each executable must emit the correct checksum and exit
successfully every time. The first two medians cover launch to exit for
4,194,304 and 33,554,432 calls. The median paired difference divided by the
additional calls estimates ns/call including loop and checksum work, cancelling
constant process overhead. System load and differences in code layout can
still affect this estimate.

Sizes sum `.text` and `.text.*` in bytes. Compare `original.o` with `app.o`
for code before host linking, including the caller and any generated helpers.
`measure-cc` records the SDK object’s sections at link time and invokes
`CC` (default `cc`) once per object with identical host inputs. The `nasm` and `native` executable sizes
include startup and linked runtime code. `output.o` measures the Clang
reassembly separately.

## Earlier CSS measurements on Linux x86-64 (unrolled output)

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
