# Step 07 — Complete architecture, ABI, and platform coverage

Status: in progress. The x86-64 and ARM (ARMv7/AArch64) rows have direct ELF writers and native in-process loading on the Linux rows, while every row is still a Gap until its gate passes with fresh execution evidence. Depends on [step 06](06-optimization-and-native-backend.md). Coordinates with [encoding/linking](08-assembler-objects-and-linker.md) and [runtime integration](09-native-runtime-and-integration.md).

## Objective

Run one portable executable program across the maintained platform matrix while allowing explicit CPU variants. Match existing promised coverage rather than declaring a Linux-only backend to be the completed ZX upgrade.

## Existing integration points

- [Wasm lowering of verified ZX](../cmd/compiler/wasm/zx_wasm.zi) and [wasm bundle integration](../bootstrap/runtime/zir_zx_wasm_install.c).
- [Browser execution integration](../bootstrap/runtime/zir_zx_wasm_web.c).
- [Target diagnostics](../tests/target_diagnostics.sh), [ARM/CPU feature tests](../tests/assembly_features.sh), and [wasm tests](../tests/zx_wasm.sh).
- [Platform and runtime coverage documentation](../docs/IMPLEMENTATION_STATUS.md).

Proposed modules: `cmd/compiler/machine/target.zi`, `cmd/compiler/targets/aarch64/aarch64.zi`, ARM encoders under `cmd/compiler/targets/armv7/`, Wasm lowering under `cmd/compiler/wasm/`, and ABI modules under `cmd/compiler/machine/`. Keep target tables explicit and dynamically sized where appropriate.

## Implementation work

- [ ] Establish exact target triples, pointer widths, endianness, data models, object formats, stack rules, symbol rules, and feature baselines from the step-01 matrix.
- [ ] Implement AArch64 instruction selection, calling conventions, stack frames, relocatable addresses, NEON operations, literal placement, branch ranges, and platform-reserved registers.
- [ ] Implement the maintained 32-bit ARM target: ARM/Thumb policy, instruction availability, 64-bit scalar operations, soft/hard-float ABI distinctions, alignment, NEON variants, interworking, and veneers.
- [ ] Complete x86-64 Windows and macOS ABI differences, including Windows shadow space/unwind requirements and platform-specific symbol/TLS/layout rules. Include additional x86 platform rows only where the matrix requires them.
- [ ] Complete Apple ARM64 rules, Android ABI/API requirements, TLS, dynamic loading, instruction-cache synchronization, and platform limits on executable memory.
- [ ] Add required 32-bit x86 support if current maintained targets promise it; do not hide a missing target behind the x86-64 implementation. New RISC-V support is separately scoped unless explicitly included in step 01.
- [ ] Lower the same portable IR directly to WebAssembly instructions, function tables, structured control flow, data, imports, and exports. Preserve numeric traps/conversions and the declared memory model at the wasm boundary.
- [ ] Support browser AOT generation and the portable instruction engine when runtime native compilation is unavailable. Do not keep generated C/Emscripten as the hidden code generator for the new ZX instruction path.
- [ ] Implement baseline and optional SIMD modes, including legal wider-vector decomposition. Match lane results with the portable engine; explicit native variants select only on compatible CPUs/OS state.
- [ ] Centralize feature discovery and target requirement matching. Cross-compilation must use the requested target description, never the build machine's CPU flags.
- [ ] Keep OS APIs in typed host capabilities or native foreign adapters. A Windows/Linux/macOS service binding is distinct from AVX/NEON instruction availability.
- [ ] Define exact failures for absent host facilities, unavailable executable memory, missing CPU requirements, unsupported native extensions, and unavailable platform toolchains.
- [ ] Supply unwind/debug mappings and profiler registration hooks for every native target, not just Linux x86-64.

## Target registry and preflight

[`cmd/compiler/machine/target.zi`](../cmd/compiler/machine/target.zi) holds the registry: one
row for every CPU/OS pair `TargetDescribe` accepts, each with exactly one
gap-policy state, its implemented CPU features and OS services, and the
milestone that closes it. `TargetPreflight` checks a target description and
its `TargetRequirements` (CPU features, OS services) against that row; only an
Implemented row passes. `ziran capabilities --json` prints the registry as
`assembly_targets`, and `ziran capabilities --assembly-target=ROW[+FEATURE...]
[--os-service=NAME]... [INPUT...]` runs the preflight before any input is read.

| Row | ABI | State | Diagnostic | Milestone |
| --- | --- | --- | --- | --- |
| `x86_64-linux` | SysV | Gap | `assembly.gap.target-unimplemented` | M2–M3 |
| `x86_64-android` | SysV | Gap | `assembly.gap.target-unimplemented` | M4 |
| `x86_64-windows` | Win64 (kernel32 boundary only) | Gap | `assembly.gap.target-unimplemented` | M5 |
| `x86_64-macos` | Apple64 | Gap | `assembly.gap.target-unimplemented` | M5 |
| `armv7-linux`, `armv7-android` | AAPCS32 | Gap | `assembly.gap.target-unimplemented` | M4 |
| `aarch64-linux`, `aarch64-android` | AAPCS64 | Gap | `assembly.gap.target-unimplemented` | M4 |
| `aarch64-windows` | Win64 | Gap | `assembly.gap.target-unimplemented` | M5 |
| `aarch64-macos` | Apple64 | Gap | `assembly.gap.target-unimplemented` | M5 |
| `wasm32-browser`, `wasm32-wasi` | Wasm | Gap | `assembly.gap.target-unimplemented` | M4 |

No general registry row is Implemented yet. Linux x86-64 machine IR,
allocation and encoding exist, `zx2native` writes static ELFs for
`x86_64-linux`, `armv7-linux`, `armv7-android`, `aarch64-linux` and
`aarch64-android` ([`machine_elf.zi`](../cmd/compiler/objects/machine_elf.zi),
[`aarch64_elf.zi`](../cmd/compiler/targets/aarch64/aarch64_elf.zi),
[`armv7_elf.zi`](../cmd/compiler/targets/armv7/armv7_elf.zi)) and a PE32+ `.exe` for
`x86_64-windows` ([`machine_pe.zi`](../cmd/compiler/objects/machine_pe.zi)), and
`zi2zx run`/`ziran run` load and execute bundles natively in process by default
on linux-x86_64, linux-aarch64 and linux-armv7
([`zir_host_native.c`](../bootstrap/runtime/zir_host_native.c),
[native_load.sh](../tests/native_load.sh)), with nothing falling back to the
engine. Rows stay Gap until each one's milestone gate passes with fresh
execution evidence; a partial stage such as
`TargetMachineLoweringSupported` never implements a row. The
`zx2native --target ARCH --platform OS`
selector implements the rows whose registry entry names an `executable`
container. A Linux
registration may also name an `ar(1)` archive of ELF64 x86-64 objects; the
executable links the members its capabilities reach and stays static
([`x86_archive.zi`](../cmd/compiler/targets/x86_64/x86_archive.zi)), and anything
outside that subset is `assembly.gap.machine-archive` naming the capability,
member and symbol. Both carry the
same text, constants and data
([`x86_image.zi`](../cmd/compiler/targets/x86_64/x86_image.zi)) and runtime
([`x86_runtime.zi`](../cmd/compiler/targets/x86_64/x86_runtime.zi)), whose only
per-OS parts are its primitives: Linux system calls, or kernel32 calls through
the image's IAT with Win64 shadow space, 16-byte alignment and volatile
registers ([`x86_win64.zi`](../cmd/compiler/targets/x86_64/x86_win64.zi)). Code
inside the program keeps the Ziran-internal convention on both. The PE imports
only what its runtime calls, is DYNAMIC_BASE/HIGH_ENTROPY_VA with base
relocations for the pointer runtime's addresses and NX_COMPAT, and commits an
8 MiB stack, so frames need no probes; every function with a prologue carries
x64 unwind data (.pdata and .xdata), and a console gets each line once it ends
where a redirected descriptor gets whole buffers. Both images also supply the
ZX Runner's file and clock services themselves
([`x86_host.zi`](../cmd/compiler/targets/x86_64/x86_host.zi)): a program that imports
`FileStatusHost`, `FileReadHost`, `FileWriteHost`, `FileRemoveHost`,
`FileRenameHost`, `DirectoryMakeHost`, `DirectoryListHost`,
`MonotonicNanosecondsHost` or `WallMillisecondsHost` with the signatures
`std/guest_files.zi` and `std/guest_clock.zi` declare gets a veneer after the
library ones instead of a host-capability gap. The linker keeps these apart
from library imports, so the ELF stays static and the PE imports only what its
veneers call. Linux veneers make the system calls directly with the path in a
4 KiB stack slot; Windows veneers widen UTF-8 paths to UTF-16 with
`MultiByteToWideChar`, convert listed names back with `WideCharToMultiByte`,
and import `GetFileAttributesExW`, `CreateFileW`, `ReadFile`, `WriteFile`,
`DeleteFileW`, `MoveFileExW`, `CreateDirectoryW`, `FindFirstFileW`,
`FindNextFileW`, `FindClose`, `QueryPerformanceCounter`,
`QueryPerformanceFrequency` and `GetSystemTimeAsFileTime` as needed. A read
or a listing grows a heap block through the runtime's resize entry, at least
doubling it, and shrinks it to the final length; the block stays allocated.
The built-in veneers carry no unwind records, since the unwind writer covers
the program's own functions only. Every other described row
fails before input/output with
`assembly.gap.machine-platform-service-unavailable` because it has no
executable writer or process-entry/`write_all`/exit runtime. Once a registry row
is Implemented, a CPU feature it does not implement (including another
family's, such as `neon` on x86-64) fails with `assembly.gap.cpu-feature`,
and a missing OS service (`process-entry`, `executable-memory`, `threads`,
`files`, `clock`, `dynamic-library`) fails with `assembly.gap.os-service`;
the row check comes first. Typed host capabilities and read-only data keep
their own `assembly.gap.*` codes. General registry preflight is reached through
`ziran capabilities`.
[Target diagnostics](../tests/target_diagnostics.sh) check every row, code,
and source/saved-IR rejection; [machine IR cases](../tests/machine_ir_cases.zi)
check registry coverage and every state.

## Execution matrix and tests

For every required CPU/OS/ABI row, record:

| Evidence | Required outcome |
| --- | --- |
| Source and saved `.zir` | Equivalent lowered instructions and behavior |
| Same portable `.zx` bytes | Successful supported execution across applicable hosts |
| Native AOT | Real executable launch, correct ABI interactions, expected results |
| Native ZX or documented interpreter-only host | Correct loader/capability/state behavior |
| CPU features enabled and masked | Correct declared-variant dispatch; stable preflight error when no implementation matches |
| Debug/unwind/profile data | Correct function and source attribution |
| Negative target cases | Clear diagnostics before invalid execution |

Run semantic tests under emulation when useful and on real hardware where ABI, OS integration, or CPU feature behavior requires it. Test phones on the owner-authorized USB Moto; preserve Wireless Debugging. GUI tests use private displays and only their own processes.

Emulation, cross-compilation, a lower-feature implementation, or another engine
does not close the selected target/feature cell. Missing target hardware leaves
the cell Unknown; missing implementation leaves it Gap.

Benchmarks run directly on Alpha's physical host only; the runner rejects
virtualization. Emulated correctness results are not native performance
measurements. If a required host is unavailable, retain its matrix cells as
incomplete rather than reporting 100% coverage.

## Exit gate

Every required row has execution evidence and every opcode has either correct target lowering or a documented portable implementation. The same portable bundle does not require platform-specific rebuilding to execute its baseline behavior. Platform-specific variants and capabilities remain explicit.

## Handoff

Deliver target tables, ABI/encoding requirements, cross-platform fixtures, hardware limitations, and execution receipts to steps 08–10. Do not infer a platform passed merely because another platform uses the same CPU family.
