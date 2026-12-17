# Current ZX04 measurements

The current SDK accepts ZX04 only. The [wire specification](image.md) is
self-contained; [earlier versions](https://ziran-lang.org/zx#versions) are
archival specifications, without command or runtime support. Rebuild older
applications and packages from source.

The [report index](suites/run-status.json) records each current suite's source
file, measurement time and SHA-256. Each suite used its own frozen inputs.
Different suites and dates must not be treated as one compiler experiment.

## Shovey and LÖVE

The [17 December seven-pair Linux capture](suites/shovey-current-20261217.md)
measured 716.044 ms for ZX04 and 1,536.698 ms for stock LÖVE 11.5 with
LuaJIT from launch through exit. The **2.146094×** ratio meets the 2× target
in this capture. All 26 metrics, rendered checkpoints and all 176 campaign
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

The [17 December capture](suites/cleverwasm-current-20261217.md) newly measured
76 of 162 pinned inputs. Each side has 20 verified warm samples per paired
workload. The geometric mean of ZX04 time divided by cleverWASM time is
**199.91×** for warm medians and **191.82×** for p95. All 76 favor cleverWASM.
The original fixed 65 alone measure **198.36×**; do not compare the larger
76-input aggregate with a historical 65-input aggregate as though their scope
were identical.

All 76 separate ZX04 profiles recorded zero interpreted entries. The ZX04
path translates the original Wasm through WABT into the C99 guest adapter and
LLVM AOT; cleverWASM JITs the original Wasm. These are warm exported calls,
not startup or application frame rate. Another 84 inputs were not remeasured
and two interrupted builds remain unknown. Their current timing arrays are empty.

## WASM-4

The [17 December browser capture](suites/wasm4-current-20261217.md) compares
stock WASM-4 2.7.1 with ZX04 using the same C cartridge. Each of four alternating
pairs runs two warmups and five samples per workload. Each sample times 128 calls
of 96 drawing operations and retains both elapsed and per-call times. All 504
repeated framebuffers match the corresponding single-call and stock checksums.

ZX04 takes **1.24×** as long on the geometric mean of median ratios and **1.21×**
on p95. ZX04 leads on three of nine medians. The widest remaining gap is in
monochrome sprites at 1.96× the stock median. Vertical lines take 1.76× as long.

The browser compiled all 31 bodies to JavaScript and linked nine numeric Wasm
roots. The separate diagnostic recorded 189 successful numeric entries, zero
guard rejections and zero interpreter entries. The current capture uses a
different ZX04 image from the earlier repeated-call report. Each comparison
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
