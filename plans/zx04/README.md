# ZX04 implementation

**ZX04 is the default and only supported executable image version.** All SDK
commands, package validation and runtime readers use the current format.
The [complete wire specification](image.md) defines the container, typed graph,
operations and verification rules. The [visual explorer](https://ziran-lang.org/zx)
defaults to ZX04; earlier versions remain documentation only.

## One program across targets

```text
C99 · TypeScript/TSX · JavaScript · Lua · Python · Java
                         │
          language semantics and module linking
                         │
         shared typed graph and portable optimizer
                         │
                 verified ZX04 image
                         │
      ┌──────────────────┼────────────────────┐
      │                  │                    │
 portable execution   native LLVM       browser execution
 downloaded guests    JIT / packaged AOT   JS / numeric Wasm
```

Shared optimizations run before serialization. The image preserves their
typed operations and effects; target code generators consume that verified
program. The same C99 modules serve all frontends. Host providers own device
I/O, rendering surfaces and service bindings.

The [LLVM backend](llvm.md) replaces the custom native backend and `zx2c`.
`ziran emit-native IMAGE.zx -o program.ll` accepts a current image and emits
LLVM IR. Established Clang toolchains generate machine code. Browser execution
has its own target lowering; Linux LLVM improvements do not establish browser
or Android speedups.

```text
download bytes → verify current header, graph and services → initialize once
                                                          │
                                                portable guest starts
                                                          │
                                        optional admitted native compilation
                                                          │
                                             replace eligible entry bodies
```

Downloaded apps can execute without a compiler or native cache. The
[adaptive guest implementation](adaptive-guest.md) is an explicit development
configuration, preserves live state and does not repeat initialization or
completed effects. Android ARMv7 execution has been measured. ARM64 dependency
and link checks do not establish physical ARM64 execution or performance parity.

## Current measurements

Each suite identifies its own date, compiler, image, module revisions and raw
samples. These reports describe separate frozen builds, not one universal score.
The [measurement summary](migration.md) and [report index](suites/run-status.json)
link the current evidence.

| Workload                                                            | Current result                                             | Remaining gap                                                                        |
| ------------------------------------------------------------------- | ---------------------------------------------------------- | ------------------------------------------------------------------------------------ |
| [Shovey, seven Linux pairs](suites/shovey-current-20261216.md)      | ZX04 658.292 ms; LÖVE with LuaJIT 1,211.593 ms             | 1.84051× speedup; the 2× target needs another 52.4955 ms saved                       |
| [cleverWASM, 76 Linux pairs](suites/cleverwasm-current-20261217.md) | ZX04 takes 199.91× as long, geometric mean of warm medians | All 76 favor cleverWASM; 86 of 162 inputs remain unpaired                            |
| [WASM-4, nine browser workloads](suites/wasm4-current-20261217.md) | ZX04 takes 1.24× as long, geometric mean of medians | ZX04 wins three of nine. Monochrome sprites take 1.96× as long. |

The cleverWASM profiles recorded zero interpreted entries. The WASM-4 cartridge
compiled all 31 image bodies to JavaScript and linked nine numeric Wasm roots.
Its separate diagnostic recorded 189 numeric successes and zero interpreted
entries. Compiled execution alone does not remove dynamic
values, memory representation or generic call overhead.

Shovey's separate campaign replay still favors LÖVE. Actions, board setup and
encoding remain the principal measured CPU gaps. The rendered score includes
storage, startup, rendering and shutdown; it cannot isolate compiler gains.

## Implementation priorities

1. Preserve exact types, integer ranges and storage identity through the shared
   graph. Prove facts across every incoming edge before removing normalization,
   boxing, checks or generic dispatch. Preserve BigInt, coercion, callbacks,
   debug hooks and collection behavior.
2. Reduce the remaining browser drawing and storage synchronization costs.
   Numeric drawing graphs now link into Wasm. Measure linked roots and actual
   entries separately from JavaScript compilation and host work.
3. Reduce measured action, decoding and encoding costs in their shared modules.
   Verify another consumer rather than specializing a benchmark by name.
4. Keep Android cold execution, first interaction, sustained use, memory pressure
   and native promotion as separate gates on real target devices.

## Verification and delivery

- Require exact results on the existing semantic suites and unchanged core
  resource budgets. A performance candidate that regresses a consumer remains
  unmerged until corrected.
- Compare the same frozen inputs in alternating pairs. Keep compilation,
  startup, warm execution and diagnostics separate. Preserve failures and
  unpaired inputs; never present smaller experiments as complete coverage.
- Verify image framing and invalid-input rejection in both readers. The header
  identifies `ZX04`, revision 4, exact total length and zero feature bits.
  Earlier headers are rejected even when a package's digest matches.
- Build, inspect, encode, run and package only the current format. Rebuild old
  images from source. Internal shared graph source filenames are not additional
  executable formats or command switches.
- Keep source commits, pushes, local checks, CI, website publication and device
  installation distinct. Public benchmark charts show current captures; older
  compiler experiments are absent from the public selector.

The installed [CUI sampling console](../../examples/cui/README.md) and the
[in-app guest checks](adaptive-guest.md) exercise actual package and guest
consumers. Their scoped reports retain their own limitations and revisions.
