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
  bounded perf map landed (M6a, ASSEMBLY/10-inspection-performance-and-cutover.md);
  the loader's JITDUMP publication is an uncommitted in-flight slice.
- Native code quality: warm native ZX remains slower than the M0 TinyCC tier
  and the engine on some kernels. Landed: Vec growth storage reuse (Alpha
  receipt `bench/results/native-resize-alpha-matched.json`, Vectors checksum
  94905000), unique-use Insert-in-place and record copy sharing in the x86-64
  machine lowering, and frame-storage sharing in the portable engine. The
  borrowed-call-argument experiment was rejected
  (`bench/results/call-borrow-alpha.md`); the machine-native call form, the
  k-nucleotide and print-heavy kernels, and the Alpha timing of the elision
  remain. Detail: plans/2026-11-15-native-speed.md, measured against
  `bench/results/` receipts.
- Checked native indirect C calls: a `#c_call` procedure value called under
  `--checks` (`LowerCall` indirect `native_abi` in
  `cmd/compiler_machine_lower.zi`, the x86-64 local bridge) passes pointer
  arguments as tokens and returns raw pointers, skipping the conversion
  `NativeForeignInvoke` gives direct `#foreign` calls. Checked Shovey traps
  in Kryon `SoftwareGlDriver` (`glGetString` from `SDL_GL_GetProcAddress`);
  plain bundles are unaffected. Route checked indirect C calls through the
  same foreign boundary on x86-64, AArch64 and ARMv7; test with a checked
  bundle calling a C function pointer that takes and returns pointers.
- Explicit gaps kept as named diagnostics: resizable-collection ownership,
  reentrant callbacks, general native string and arbitrary-host instructions
  (ASSEMBLY/gap-policy.md).

## Compiler and tools

- C converters (`cmd/c2zi/`): wire build and install targets, usage and CI, then register `tests/c_roundtrip_cases.zi` and extend the matrix for NUL printing, C static linkage and native argv.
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
- Borrowed call arguments for the machine-native call form (aggregate
  arguments and results stay named gaps, ASSEMBLY/README.md); then measure
  the Records kernel against C on Alpha (receipt
  wasm-tier-alpha-2026-11-15-native.json).
- Proof-carried bounds elision under `--checks`: let native code consume
  the heap roots that `LirProvenCovers` only reports in
  `cmd/compiler_lowered_proven.zi`. A count-bounded loop
  (`for i: 0..v.count - 1 { v[i] }`) still keeps its check: the offset edge
  `count - 1 < count` needs a finite count interval, which a Vec count, a
  global or a loop-carried value lacks; only an explicit `if i < count`
  guard proves such a read, and no wasm-tier kernel has one, so the Alpha
  timing of the elision is still unmeasured. Test with
  `tests/proven_pointer_cases.zi`, `tests/guarded_index_ranges.sh`,
  `tests/trust_boundary_cases.zi`.
- Metaprogramming, unblocked now that self-hosting is past S5: `#modify`
  notes, `type_info`, the compiler message loop, build-as-a-Ziran-program,
  `#bake_arguments` and SOA layout. Do these last.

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
- Trace the k-nucleotide 128 KiB fixed-array value-copy loop in the native
  and Wasm lowerings before changing the benchmark source; preserve value
  semantics for arrays that may escape or alias.
- `arrays.zi` and `loops.zi` example programs trail the Wasm tier by 25-40%;
  profile each print-heavy loop before optimizing.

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

## Proof and semantics

- Defined allocation-failure behavior for owned operations (docs/OWNED_VALUES.md);
  extend the owned-field tests.
