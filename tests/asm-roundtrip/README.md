# Assembly round trips

From the SDK root on x86-64 Linux, run `python3 tests/asm-roundtrip/verify.py`.
Requires Python 3, Clang 19, `ld.lld-19`, GNU `nm`, NASM, `qemu-arm` and
`qemu-aarch64`. Missing tools and failed commands fail the suite.

ARM32 also needs an ARM EABI compiler-rt builtins archive for numeric conversions.
Set `ARM_BUILTINS` to its path or use the installed LLVM archive under
`~/Android/Sdk/ndk/`. The test links only required compiler helpers statically.

Each case checks a known nonzero exit status. Clang or NASM assembles
an independent reference, which must produce the known status without output.
The test builds one ZX image, deletes its input, runs the image and exports
that same image to all three architectures. Both ARM targets run under QEMU
user mode. x86-64 runs directly on the host.

The exported object contains ZX functions, not a Linux entry point. The test
locates the single module's `__c_main` by its saved function index and links
its generated typed body to a freestanding caller. LLD discards unreachable
managed wrappers. The caller supplies the native ZX memory prefix, a zeroed static arena
in module slot zero and a separate 1 MiB shadow stack. The test checks stack
restoration. These programs require no managed module initializers or dynamic
allocation. Unsupported runtime operations and generated guard failures trap.
No reference object or ZX interpreter is linked into the exported run.

Fixtures cover integer loops, unaligned accesses, nested calls with saved
registers, VFP and AArch64 floating-point conversion, NEON lanes and SSE2
stack transfers. `branch.s` runs the same binary with EOF and three input
bytes to cover less-than, equal and greater-than paths. The test host binds
only the image's `__c_getchar_direct` function to a Linux one-byte read.

## Compiler-generated inputs

Run `python3 -B tests/asm-roundtrip/exposure.py` to compare unmodified
Clang 19 `-O2` assembly for x86-64, ARMv7, Thumb-2 and AArch64 with saved ZX.
The test also needs `llvm-mc-19` and `spec/zx-spec/build/zx01-check`.
It runs nine programs in each mode on the bytes 0, 11, 129 and 255. Each
native result must agree with an independent expression, then the saved image
must agree on exit status and both output streams after source removal.
Any build failure or mismatch fails the suite. `--smoke` selects the x86-64
linear case, and `--forms` lists the distinct LLVM opcode names per mode.
These counts measure the instructions present in the test sources. Individual
branches can remain unexecuted, and the corpus covers only part of each ISA.
