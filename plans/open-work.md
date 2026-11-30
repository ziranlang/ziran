# Open work

One line per undone item, with its location and how to test it. Delete the
line when the work lands. Keep detail in the referenced plan.

## Native assembly target (ASSEMBLY/)

- M5 objects and linking: Mach-O, a real Windows host run, and an
  in-process loader; test with `tests/zx_windows_parity_cases.zi` plus
  per-row tests. Landed slice:
  `zx2native --platform windows` writes PE32+ with x64 unwind data and console
  line mode; both Linux and Windows executables supply the file and clock
  services; and a `NAME.library` registration may name an `ar(1)` archive of
  ELF64 x86-64 objects, whose reached members link into a static Linux ELF
  with their text, read-only data, writable data, zero fill and relocations,
  each capability's veneer calling its member directly.
- M6 inspection and cutover: the owner's full before/after ZX comparison on
  Alpha's physical host. Linux `.eh_frame`, the debug attachment and the
  bounded perf map and loader JITDUMP publication landed (M6a,
  ASSEMBLY/10-inspection-performance-and-cutover.md). Live perf injection
  validation on Alpha remains pending.
- Native code quality: warm native ZX remains slower than the M0 TinyCC tier
  and the engine on some kernels. Landed: Vec growth storage reuse (Alpha
  receipt `bench/results/native-resize-alpha-matched.json`, Vectors checksum
  94905000), unique-use Insert-in-place and record copy sharing in the x86-64
  machine lowering, and frame-storage sharing in the portable engine. The
  borrowed-call-argument experiment was rejected
  (`bench/results/call-borrow-alpha.md`); the machine-native call form and
  the Alpha timing of the elision remain. Detail: plans/2026-11-15-native-speed.md, measured against
  `bench/results/` receipts.
- Checked indirect C calls on AArch64 and ARMv7: calls through `#c_call`
  procedure values under `--checks` stop at
  `assembly.gap.checked-indirect-c-abi`; port the x86-64 ForeignIndirect
  bridge (`cmd/compiler_machine_lower.zi`, `zir_host_native_x86_64.c`) to both
  and test with `make android-parity` on the Pixel and Moto.
- Explicit gaps kept as named diagnostics: resizable-collection ownership,
  reentrant callbacks, general native string and arbitrary-host instructions
  (ASSEMBLY/gap-policy.md).

## Compiler and tools

- ZX Runner: generated icons, the window capability set with its desktop
  host in `zx`, Kryon apps ported onto it with Kryon's players removed, and
  the Android ZX Runner APK; test with `make check CHECK_FILTER=install_user`,
  a Kryon example through plain `zx` on a private Xvfb, and adb VIEW intents
  on the Moto and Pixel. Detail: plans/2026-11-23-zx-runner-platform.md.
- Self-hosting S16-S18: port the remaining compiler C to Ziran (portable
  linking, the ZX command runner, the embedding and execution APIs, the Wasm
  provider, inline assembly, the editor service and the tool drivers), then
  prove the stage-0 to stage-2 fixed point; gate every step with
  `make check-bootstrap`. Detail: plans/2026-11-14-self-hosting.md (active
  lane).
- Borrowed call arguments for supported internal machine-native calls
  (ASSEMBLY/README.md); then measure
  the Records kernel against C on Alpha (receipt
  wasm-tier-alpha-2026-11-15-native.json).
- Metaprogramming, unblocked now that self-hosting is past S5:
  the compiler message loop, build-as-a-Ziran-program,
  `#bake_arguments` and SOA layout. Do these last.

## TypeScript projects and converter pairs (roadmap)

Target design: docs/ARCHITECTURE.md (Target architecture) and
docs/NATIVE_TYPESCRIPT.md (Roadmap). Guarantee framing: a complete swap within
the verified common subset, never "any Go, C or TypeScript".

- `ts2zi` (flagship): a standalone tsgo-based converter, like `cmd/go2zi`,
  that reads a whole `tsconfig.json` project and writes checked `.zi`
  modules plus an inventory, with diagnostics at the authored `.ts`/`.tsx`
  span; tsgo resolves types, the Ziran front end keeps the no-`any`/no-`null`,
  ownership and borrow rules. Test: every `tests/native_tsx_cases.zi` program
  converts, checks and bundles to `.zx` with the same output as today's
  direct frontend; then retire `cmd/compiler_tsx.zi`.
- `zi2ts`: a TypeScript exporter from checked ZIR, paired with `ts2zi`. Test:
  every `examples/` program exports, passes tsgo's strict check and prints
  the same output under Node as its native build.
- Three-assertion round-trip gate for `zi2go`/`go2zi`, `zi2c`/`c2zi` and
  `zi2ts`/`ts2zi`: (1) pass-1 semantic equivalence of the recovered IR,
  (2) a pass-2 fixpoint reproducing the pass-1 source byte for byte and the
  IR one to one, (3) bit-identical IR, including optimized IR, across repeated
  runs. Extend `tests/go_roundtrip_cases.zi` and `tests/c_roundtrip_cases.zi`
  to compare saved `.zir` output (today they compare behavior and, for Go,
  file hashes); test with `make check CHECK_FILTER=roundtrip`.

## Rejected research (do not adopt)

From the Lean 4 study (2026-11-18), measured-only rule: runtime reference
counting or RC headers; tagged scalars and boxed value words; closure
unboxing; Lean's Task thread pool or any permanent background service
(`std/thread_linux.zi` pthreads with explicit joins suffice); lambda_RC's
formal borrow calculus as a source contract; Perceus-style reuse checks for
immutable structures; syntax extension or notation commands; type classes
and instance-implicit search; coercion class chains; auto-bound implicits;
dependent types or proof terms in the checked language; mandatory
proof-carrying indexing; `termination_by` proofs for all procedures;
invoking Lean or an SMT solver inside `ziran` or `.zx` loaders; trusting
cached proof bits without re-check; for now multi-process worker isolation,
intra-command incremental elaboration, and remote artifact caches.

## Benchmarks

- Publish the Kryon visual-workload table (mean and p95 per scene and
  resolution) once a clean pushed Kryon revision is measured; validate frame
  hashes, sample counts and the Ziran pin; entry point
  `bench/bench.zi -- wasm-tier --standard --host-gate --samples 11`.

- Strict five-core ASSEMBLY before/after campaign: the report processor
  (`bench/assembly_compare.zi`) and collector (`bench/assembly_collect.zi`)
  wait for the new-native ZX cell; run collection only on Alpha's physical
  host with fresh attestation; test: `--validate` accepts the plan and the
  generated report lists no missing core cells.

## Learn

- Record more real builds, instruction-window search on CPU, a learned cost
  model, Alpha GPU experiments, and learned compiler decisions
  (plans/2026-11-15-learning-compiler.md); measure each on Alpha through
  `bench/bench.zi`.
