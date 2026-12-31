# Assembly round trips

From the SDK root on x86-64 Linux, run `python3 tests/asm-roundtrip/verify.py`.
Requires Python 3, GNU Make, Clang 19, `ld.lld-19`, NASM, `qemu-arm`,
`qemu-aarch64` and static Linux development libraries for all three ABIs.
On Debian 13 install `libc6-dev`, `libc6-dev-armhf-cross`, `libc6-dev-arm64-cross`,
`linux-libc-dev-armhf-cross`, `linux-libc-dev-arm64-cross`,
`libgcc-14-dev-armhf-cross` and `libgcc-14-dev-arm64-cross`. For a local
installation, extract the six cross packages under one directory and set
`ZIRAN_CROSS_ROOT` to that directory (the parent of `usr`). The default is
`~/.local/opt/ziran-linux-cross` if present, otherwise `/`.

Clang or NASM assembles each independent reference. Its exit status must
match the known result for every input and both output streams must be empty.
The test then builds one ZX image, deletes the input, runs the saved image and
exports the same bytes to ARMv7, Thumb-2, AArch64 and x86-64. The three ARM
modes run under QEMU user mode. x86-64 runs directly on the host.

`verify.py` builds the SDK portable runtime, context and native binding code
once per architecture per run. Each executable links its own reassembled
export and `initialized.c`. The host loads the embedded `zx_image`, binds
native bodies with `zx_native_bind` and invokes `zx_initialize` to run the
image's module initializers. These can be interpreted. The host rejects a
missing or interpreted `__c_main` before calling it through `zx_call_direct`.
Both the native stack pointer and the ZX shadow stack must be restored.

`rip-float.s` and `rip-double.s` read initialized `.rodata` through RIP-relative
operands. `rip-index.s` selects four table entries using stdin. The expected
results stay in the test driver. The linked host supplies no fixture data.
Other cases cover nested calls, unaligned accesses, widening reductions,
VFP, NEON, SSE2 and Clang-generated control flow on all three input ISAs.

## Compiler-generated inputs

Run `python3 -B tests/asm-roundtrip/exposure.py` to compare unmodified
Clang 19 `-O2` assembly for x86-64, ARMv7, Thumb-2 and AArch64 with saved ZX.
The test also needs `llvm-mc-19` and `spec/zx-spec/build/zx01-check`.
It runs thirteen programs in each mode on the bytes 0, 11, 129 and 255. Each
native result must agree with an independent expression, then the saved image
must agree on exit status and both output streams after source removal.
Add `--exports` to build and run each source-free ZX image on all four output
targets using the same initialized host and stack checks as `verify.py`.
The default export run adds 832 native executions. Use `--matrix --exports`
for all 156 programs at `-O0`, `-Os` and `-O2`, yielding 2,496 native executions.
At `-O0`, ARMv7 and Thumb-2 use Cortex-A15 instructions so the freestanding
reference can divide integers without the external EABI runtime. Each mode
and optimization level has a minimum opcode count. ARMv7 and Thumb-2 share a
runtime. The test also checks the Thumb function markers before assembly.
Any build failure or mismatch fails the suite. `--smoke` selects the x86-64
linear case, and `--forms` lists the distinct LLVM opcode names per mode.
For a focused check, repeat `--case` with the desired names. For example,
`--case cross_word --case variable_shift --matrix --exports` exercises
64-bit products, carries and variable shifts on the four architectures.
A focused run omits the unrelated controls and whole-suite opcode minimum.
These counts measure the instructions present in the test sources. Individual
branches can remain unexecuted, and the corpus covers only part of each ISA.
