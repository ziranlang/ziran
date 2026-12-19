# Benchmark measurements

The current SDK accepts ZX01 only. The [wire specification](../zx/image.md) is
self-contained and defines the only supported image version. Rebuild older
applications and packages from source.

The [report index](suites/run-status.json) records each current suite's source
file, measurement time and SHA-256. Each suite used its own frozen inputs.
Different suites and dates must not be treated as one compiler experiment.

## Shovey and LÖVE

The archived [17 December seven-pair Linux capture](suites/shovey-current-20261217.md)
measured 716.044 ms for ZX04 and 1,536.698 ms for stock LÖVE 11.5 with
LuaJIT from launch through exit. The **2.146094×** ratio meets the 2× target
in this capture. The current ZX01 target still needs a new seven-pair run.
All 26 metrics, rendered checkpoints and all 176 campaign
final boards passed validation. The separate execution replay recorded
407,595 compiled closure entries across 704 entered bodies out of 2,931
linked bodies, with zero interpreted entries. Host/provider calls and
unentered bodies are outside that proof.

| Separate campaign phase, median ms |    ZX04 |   LÖVE |
| ---------------------------------- | ------: | -----: |
| Board setup                        |  44.313 |  9.773 |
| Actions                            | 118.180 | 29.315 |
| Encoding                           |  49.548 |  8.114 |

Actions remain the largest absolute game-logic gap. The uninstrumented
campaign takes 340.516 ms on ZX04 and 213.230 ms on LÖVE. Phase measurements
belong to a separate instrumented replay and cannot be summed into the
rendered score. Subtracting measured move-write spans from each rendered
launch gives a **1.534938× diagnostic ratio**, retaining other I/O, startup,
rendering and shutdown. The rendered win does not establish faster game logic.
The 16 December 1.840510× batch and older 1.976× batch are historical;
cross-batch differences do not isolate one compiler optimization.

## cleverWASM

The [full 17 December run](suites/cleverwasm-full162-20261217.md) attempted all
162 inputs. Of those, 152 produced complete pairs with 20 warm samples per
engine. All 152 favored cleverWASM. The geometric mean of ZX04 time divided by
cleverWASM time was **219.18×** for medians and **213.50×** for p95. The ten
unpaired inputs remain in the report with their failure reasons.

The archived Ziran build translated Wasm through WABT and the C99 guest adapter
before LLVM AOT compilation. cleverWASM used its JIT on the original Wasm.
These measurements cover warm exported calls only.

## WASM-4

The [17 December browser capture](suites/wasm4-current-20261217.md) compares
stock WASM-4 2.7.1 with ZX01 using the same C cartridge. Each of four alternating
pairs runs two warmups and five samples per workload. Each sample times 128 calls
of 96 drawing operations and retains both elapsed and per-call times. All 504
repeated framebuffers match the corresponding single-call and stock checksums.

ZX01 takes **1.24×** as long on the geometric mean of median ratios and **1.21×**
on p95. ZX01 leads on three of nine medians. The widest remaining gap is in
monochrome sprites at 1.96× the stock median. Vertical lines take 1.76× as long.

The browser compiled all 31 bodies to JavaScript and linked nine numeric Wasm
roots. The separate diagnostic recorded 189 successful numeric entries, zero
guard rejections and zero interpreter entries. The current capture uses a
different ZX01 image from the earlier repeated-call report. Each comparison
uses its own stock timings. Linux LLVM and cleverWASM remain separate measurements.

## Downloaded apps and remaining gates

The [adaptive guest report](adaptive-guest.md) separates portable startup,
first interaction, later native admission and entry replacement. ARMv7 device
checks, Linux checks and ARM64 linking are distinct outcomes. Physical ARM64
execution, memory protections and presentation measurements remain open.
Downloaded current images execute through the portable runtime without
waiting for AOT. Native promotion is an explicit development configuration.

The shared core, language, UI and provider suites retain their individual
measurement times in the report index. Compiler commits do not refresh saved
compatibility results. A suite is current only for its recorded inputs;
unmeasured APIs and unsupported targets remain explicit.
