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
- Procedure literals in file-scope initializers, record field defaults and
  polymorphic procedure bodies (each rejected today). Test: add those
  positions to the `.zi` closure module in `tests/native_tsx_cases.zi` on C,
  Go, the engine, native and Wasm from source and saved IR.
- Metaprogramming gaps: generated local procedure declarations and literals
  inside a procedure-body `#insert` (index-based function handles through the
  link, specialization and compile-time call paths, moving functions out of the
  fragment program, deterministic renaming, per-specialization creation);
  compile-time `using Enum;` inside `#run` procedures; `.Member` shorthand in
  compile-time arguments and comparisons (`#run F(.Green)`, `color == .Green`).
  Test: `tests/insert_source_cases.zi` and `tests/match.sh`.

## TypeScript projects and converter pairs (roadmap)

Target design: docs/ARCHITECTURE.md (Target architecture) and
docs/NATIVE_TYPESCRIPT.md (Roadmap). Goal: complete Go and complete
TypeScript, with tsgo converted to Ziran by `go2zi` so the TypeScript frontend
runs natively.

- **tsgo integration.** Pin `microsoft/TypeScript` at
  `ff58cae186b22de659bdf530156509475f73531a`. Its Go compiler lives in the
  `tsc` submodule, `github.com/microsoft/TypeScript/tsc`, and needs Go 1.27.
  Build the private descendant module
  `github.com/microsoft/TypeScript/tsc/ziranbridge` against that pinned
  subtree; the conversion path uses the same pin as go2zi. Go's
  internal-import rule permits that descendant path. Keep the fetched source and build under `work/ts2zi/`.
  tsgo API mode offers a process protocol and a JavaScript client. Its
  experimental protocol and exposed queries are useful for editor tooling. The
  converter needs direct access to checker symbols, instantiated/contextual
  types, resolved signatures and module identity at AST spans, so it will use
  the pinned compiler packages. Keep project setup and AST/checker access
  behind the bridge, with versioned, deterministic resolved facts and UTF-8
  source ranges for lowering. The standalone optional build leaves the C
  bootstrap independent of Go and Node. Convert the same pin and bridge
  through go2zi once its Go package/runtime coverage is proven. The converted
  checker uses go2zi's precise tracing GC within the converted Go heap.
  Require equivalent resolution, diagnostics and generated artifacts from both
  builds before shipping the native build with no Go dependency.
- **TSX parity and cutover.** Load `tsconfig.json` and follow tsgo's module
  graph. Reuse Ziran's native module resolver and checked TypeScript
  declaration projection for Ziran package exports, aliases and cycles.
  Resolve declaration interfaces before checking mixed-language bodies. Lower
  the resolved AST to ordinary editable `.zi`, with a deterministic source map
  for source spans, caller locations and diagnostics. Stage output and publish
  the modules and inventory only after the ordinary Ziran checker and borrow
  checker accept them. First match the positive and negative
  `tests/native_tsx_cases.zi` fixtures, including current explicit native
  contracts, distinct package type identities, native `.zx` execution and
  authored spans. Then route `ziran` through the converter and remove
  `cmd/compiler_tsx.zi`, checking the normal CLI, package, saved-IR and cache
  paths.
- **Typed native contracts.** Ship an importable `ziran:contracts` declaration
  module. Unique-symbol brands and checked ambient descriptors carry type
  arguments, literal operands and stable symbol identity. Law descriptors
  express typed predicates over target procedures and lower to `#law` with
  certificate obligations handled by the normal proof checker. `Owned<T>`,
  `Scoped<T>` and native reference/view descriptors carry ownership and
  lifetime intent. A check descriptor binds a typed predicate or checks-only
  block to `#checks`. `Run<Expr>` and `TypeInfo<T>` bind typed compile-time
  expressions to `#run` and `type_info`. A `Modify<T, Predicate>` descriptor
  maps to the existing generic `#modify` predicate. `CCall<Signature>` and
  `Foreign<Signature, Library, Symbol>` carry the checked callback ABI and
  explicit external target. Resolve metadata by imported symbol, require typed
  descriptors and statically evaluable operands, and emit named authored
  diagnostics for forged, malformed, unsupported or target-incompatible
  contracts. The common Ziran checker remains responsible for compile-time
  execution, proofs, ABI, capabilities and borrow/ownership rules.
- **Complete TypeScript semantics.** Keep full upstream TypeScript semantics
  in ordinary TypeScript modules and explicit ownership and borrow checks at
  typed native boundaries. Represent optional members and `T | null |
  undefined` with distinct value/null/undefined tags, and preserve member
  presence where JavaScript observes it. Lower `?.`, `??` and equality using
  the corresponding branches. Represent `any` and `unknown` as tagged dynamic
  values with checked access and the appropriate TS narrowing, including
  `typeof`, `instanceof` and type predicates. Preserve JavaScript identity and
  shared mutable captures in a managed heap for escaping objects and closures,
  using the precise GC infrastructure from go2zi with explicit roots and
  handle boundaries. Keep Ziran native references and scoped values subject to
  normal lifetime checks on all paths into that heap. Use tsgo's conformance
  suite, native TSX fixtures and full-stack examples to check diagnostics and
  runtime behavior. Runtime code generation and other constructs with an
  incompatible compiled meaning receive narrow named errors tied to the actual
  operation, such as dynamic `eval` when arbitrary source execution is
  required.
- **zi2ts and pair completion.** Export executable TypeScript from checked
  ZIR. Encode fixed-width integers, value records, reference/view behavior,
  defer, and capabilities explicitly where JavaScript has different behavior.
  Every `examples/` program must pass strict tsgo checking and match native
  stdout and exit status under Node. Then enforce pass-1 semantic equivalence,
  pass-2 source and IR fixpoint, and repeat-run deterministic checked and
  optimized IR for the pair. Publish compiler and website status at the
  coverage the gates verify.
- `go2zi` for complete Go, with tsgo pinned privately as the target and the
  `zi2go` inverse parity sweep (151 programs: 92 exact Go, 119 recovered on
  2026-11-30) as a separate mandatory gate. Milestones, with effort estimates
  that are not completion claims:
  1. Inventory of tsgo's packages, dependencies and Go features, with a
     reproducible build profile and negative diagnostics (2–4 days).
  2. Package graph and init order, aliases and method sets, checked generic
     specialization, exact multiple assignment and evaluation order, closures
     with escaping captures, and range semantics (2–4 weeks).
  3. The precise tracing runtime (lane `glm-ziran-ziran-go-runtime`, reviewed
     by the go2zi lane): type descriptors, explicit roots and safepoints,
     interior pointers, escaping objects, dynamic interfaces and maps,
     goroutines, channels, `select`, `sync`, and `defer`/`panic`/`recover`.
     Collection runs on allocation, not as a background service; native Ziran
     stays manual (4–8+ weeks, highest risk).
  4. The source-converted Go standard library tsgo needs, with a narrow
     native boundary for Go's runtime, `unsafe`, assembly and OS code
     (4–8+ weeks).
  5. Converted tsgo checks, builds and passes its own test corpus, with its
     TypeScript diagnostics and output compared against the original tsgo
     (2–4+ weeks).
  Test: the full retained checks and the 151-program sweep stay green at
  every milestone.
- Go standard library as Ziran std, after the language features tsgo needs,
  in unblocking order: `unicode/utf8`, `strconv`, `math`, `sort`, `slices`,
  `maps`; `bytes`, `strings`; `encoding/*`, `hash/*`; `compress/*`,
  `crypto/*`. Emit manual-memory Ziran only where ownership, lifetimes and
  every alias are statically proven or an explicit allocator contract exists;
  escaping and dynamic cases keep the collector behind a clear boundary. Each
  package passes the original Go package tests and is exposed through `zi2c`
  and `zi2ts` with explicit ownership contracts. Measure against Go only with
  `bench/bench.zi` on Alpha's physical host. Where a package overlaps an
  existing Ziran std module (Unicode, JSON, compression, hashing), keep the
  one that is correct and measured faster and remove the other, never before
  equivalence evidence.
- `c2zi` corpus: 10 of the 31 c2go test programs import and pass the C, Go
  and native routes; the engine route rejects libc imports by design. The
  remaining 21 gaps are ranked in `work/c2zi/next-corpus/README.md`. Test:
  `make check CHECK_FILTER=c_roundtrip`.
- C converter fixpoint: `tests/roundtrip_ir.zi` holds the gate (second
  conversion, checked IR and optimized LIR), and 27 of the 38 named
  `c_roundtrip` fixtures still change on the second `c2zi` pass. Causes found
  so far: procedures that
  the first pass inlined are dropped as unreached; generated `c2zi_` names
  (`c2zi_local_N`, `c2zi_it_index`) are escaped again; `zi2c`'s staged
  pointer writes (`T* v = &(*p)`) are not folded back; cast and compound
  assignment forms change between passes (`cast(s64)(cast(s32)(3))`, `+=`);
  `multi_unit` stops at `c2zi.array.decay`. Test: add `fixpoint = true` to
  the fixture in `tests/c_roundtrip_cases.zi`, then
  `make check CHECK_FILTER=c_roundtrip`.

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
