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
  bridge (`cmd/compiler/machine/machine_lower.zi`, `zir_host_native_x86_64.c`) to both
  and test with `make android-parity` on the Pixel and Moto.
- C imports for AArch64 and ARMv7 executables: the ARM ELF writers emit
  static images only, and the in-memory ARM route cannot call foreign C
  functions. Add dynamic imports and AAPCS64/AAPCS32 call veneers, including
  variadic and float rules, then procedure-typed callback arguments such as
  `qsort` comparators, which x86-64 executables get first.
- Concurrent `--checks` slot creation from two ARM threads: port the x86-64
  spin lock to ARMv7 and AArch64.
- Explicit gaps kept as named diagnostics: resizable-collection ownership,
  reentrant callbacks, general native string and arbitrary-host instructions
  (ASSEMBLY/gap-policy.md).

## Compiler and tools

- Compiler sharing: finish target-specific measure/write orchestration and
  container segment/text planning, then extend checked source-body sharing;
  compact function layout, encoder owner lifecycle, global offset lookup,
  initialization and static ARM data planning are shared. Allocator liveness
  and independent allocated verification now schedule affected blocks instead
  of repeated full scans. Preserve target semantics and diagnostics.
  Baseline, candidate boundaries and acceptance gates:
  [compiler structure and efficiency](2026-12-04-compiler-structure.md).
- Compiler turnaround: the measured warm `cmd/zi2c.zi` check improved by
  1.53 times and unchanged engine regeneration by 5.97 times. Neither result
  establishes the requested tenfold reduction in complete conversion time.
  Reduce the remaining parsing, cache hashing/restoration and global checking
  costs without skipping required work; address the measured 5.5% empty-cache
  regression. Measure the Go converter's shared local-exposure index on Alpha;
  its proof policies remain equivalent to the previous package scans. Keep cold,
  warm and full conversion measurements separate.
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
- Record field defaults, including procedure literals (record defaults
  themselves are unsupported today). Test: add those positions to the
  `.zi` closure module in `tests/native_tsx_cases.zi` on C,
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

- **tsgo integration.** `ts2zi` pins `microsoft/TypeScript` at
  `ff58cae186b22de659bdf530156509475f73531a`; its Go compiler lives in the
  `tsc` submodule and needs Go 1.27. The bridge module
  `github.com/microsoft/TypeScript/tsc/ziranbridge` builds against that pinned
  subtree natively and as Go WebAssembly for the browser, and the
  hand-written TSX frontend is removed. Convert the same pin and bridge
  through go2zi once its Go package/runtime coverage is proven. The converted
  checker uses go2zi's precise tracing GC within the converted Go heap.
  Require equivalent resolution, diagnostics and generated artifacts from both
  builds before shipping the native build with no Go dependency.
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
- **zi2ts and pair completion.** The pair covers scalars, native-width integers,
  value records, fixed arrays, checked native integer shifts, internal callback
  values with nested signatures, native pointer
  storage, and checked generic callbacks, mutable field constraints and
  checked generic scalar arithmetic. Authored catches preserve native-width
  division and remainder zero-divisor `RangeError` completions across modules
  and callbacks, including `finally` overrides and collection-safe error roots.
  Required scalar overloads cover multiple arguments and direct symbolic calls,
  including open imports, package visibility and selected nested and interleaved
  `#load` sections with file-private declarations.
  Generic forwarding carries these constraints through loaded procedures,
  multiple calls and recursive dependencies. Native checker declarations retain
  the selected member of a scalar overload through a file-private bare import.
  Symbolic calls also retain overload descriptors when the imported module stays
  native, including renamed and open imports with requester-specific package access.
  Native C and Go preserve ordinary file-private bare-import calls and procedure
  values from source and saved IR, including the callee scope during C inlining.
  Generic contracts retain lexical captures and numeric capture bounds. Native
  source projection retains generic literal bodies and reconstructs concrete
  checked capture environments, including nested callbacks, owned snapshots
  and scoped pointer updates; source and saved IR share the projection.
  Recursive generic ownership bounds now retain capture requirements through
  checked substitutions, including generic record applications and owned Vec
  storage. Named owned and scoped callable applications retain their checked
  signature and declaration identity in API and source projection.
  Keep the source, checked IR and optimized IR
  fixpoint gate in `tests/zx_lowered_parity_cases.zi`.
  TypeScript module constants retain named build guards, imported aliases and
  boolean comparisons as compile-time conditions on native re-import.
  Preserve
  authored build conditions and their branches through source export and
  re-import; a single configured checked graph cannot recover its discarded
  branches. Guarded analysis retains integer `#defined` values and accepts
  the language's integer compile-time conditions; whole-body ownership,
  storage/layout and effect obligations still prevent publishing a complete
  guarded graph. Canonical layout evidence now retains guarded sizes,
  alignments and field offsets for concrete records, unions, enums, arrays
  and instantiated generics, including guarded capacity arithmetic. Typed
  requests keep this evidence separate from runtime target layouts, callback
  environments, foreign ABI and reflection. Slice elements with unresolved
  storage, record attributes and abstract types still require layout proofs;
  canonical evidence alone does not discharge the original obligations.
  Referenced bodies retain cleanup execution in reverse
  registration order at scope exits, returns, named loop transfers and case
  fallthrough, with separate continuations and return values evaluated first.
  Read-only raw callback evidence follows protected inputs through this graph,
  guarded joins and loop backedges; general call effects remain unresolved.
  Result-exit evidence follows cleanup execution with complete successor
  coverage, so aborting or diverging cleanup cannot create a false missing
  return. Ordinary and guarded fallthrough paths still require return values.
  Native result-exit checking also follows reachable checked statement edges
  after cleanup expansion, including named loop transfers and dead breaks.
  Guarded plain-storage classification combines canonical layouts with every
  instantiated field type for records, unions, enums and fixed arrays. Bodies
  with plain storage discharge body, storage and mutation obligations after
  complete expression, control, cleanup and result checking. Mutations follow
  writable access paths through nested fields and fixed-array elements;
  indexing retains the source's runtime check policy.
  A separate declaration inventory seeds every root procedure and validates
  unused constants, globals, concrete record fields, enum values, defaults,
  libraries and using targets across all source guards. Enum expressions share
  native syntax and checked signed-64 arithmetic with ordered earlier-member
  scope; retained guarded values serve repeated lookups.
  Physical statement and member positions survive comments, blank lines and
  conditional record/enum capture. Assertions share compile-time integer truth
  conversion with conditions; outcomes retain their failing configurations.
  The provisional module report combines that inventory with body and plain-global storage
  analysis. An explicit input-root inventory and a Boolean fixed point over
  import edges restrict declaration, root-body and assertion evidence to each
  module's availability, joining every path without enumerating profiles.
  Condition coverage and import reachability grow together: known true/false
  regions admit a condition only where its module and evaluation context are
  available, and additional paths revisit only newly admitted regions. Module
  argument environments retain supplied literals independently of reachability;
  the guarded fixed point validates and binds only admitted instances. Unknown
  names and invalid values remain distinct from omitted defaults, while reordered
  and explicit default arguments share module identity. Closed environments
  recheck configuration-input conflicts when their availability grows. Checked
  floating literal casts and comparisons preserve declared precision.
  Source-only imports capture their
  declarations, bodies, records and loaded files without configured condition
  selection or assertion execution. Independent expansion of inline modules
  and file-scope inserts remains open on that path, with explicit diagnostics.
  Ordinary overload declarations now share structural parameter comparison
  with native checking, retain named-argument identity, and reject duplicate
  declarations under overlapping availability even when unused. Outer defaults
  and `using` do not distinguish overloads; aliases retain their authored names.
  Program-export directives bind to procedures in captured reader order under
  their exact guards, including conditional alternatives and loaded-file
  boundaries. Duplicate/dangling directives, overlapping external symbols and
  exported ordinary overloads are rejected. Foreign declarations retain pending
  bindings without claiming implementation symbols. Source order survives deep
  copy and private parser caches; malformed pool links and load boundaries are
  rejected. The report is not a checked export certificate.
  Ordinary names precede the foreign namespace under their exact guards,
  including procedure values, imports, file-private loads and cycles; foreign
  declarations cannot make an otherwise invalid ordinary call type-check.
  Foreign value uses require one declaration under each guard, independently
  of argument types. Local native calls share the imported-name ambiguity and
  visibility resolver; unused aliases and repeated import paths retain their
  declaration identities. Validated procedure attributes discharge only their
  exact guarded declaration contracts; ABI, effect and resource obligations
  remain independent. Native C procedure values preserve qualified foreign
  imports and re-export paths through entry linking from source and saved IR.
  Go source export preserves raw foreign C procedure addresses and reuses
  the canonical cgo callback entry for bound program exports, including
  re-export paths, nested callback signatures and global initializers.
  Go re-import recovers nested callback signatures and declaration identity
  across modules and program exports after validating the complete type
  graph, C declarations and Go conversion bodies. Recovered retention flags
  preserve callback names on repeated Go export. C re-import escapes reserved
  external names, including module-prefixed exports, without changing their
  linker symbols or ordinary retained declaration names. Foreign callback address
  getters, bound aliases and typed-pointer invokers still need validated
  recovery. Native ABI, effect and resource evidence retains
  its independent proofs.
  Quantified record declarations, enum attributes, generic/foreign overload
  sets, foreign implementation exports, laws and resource-bearing globals still
  require proofs independent of an empty body worklist.
  Closed direct-call graphs include recursive components and propagate an
  unresolved callee back through callers under its exact guard. Unused storage
  is checked too. Pointer, borrowed and owned storage, nested environments,
  foreign and indirect calls still require their remaining proofs.
  Native callback eligibility follows individual
  string and byte-view definitions through checked control flow, including
  overwrites, alias copies and loop-local resets; general record-field storage
  updates still use the existing conservative proof.
  The general `zi2ts` runtime
  (`Map`, byte views, exceptions, Node APIs) must re-import with complete
  TypeScript semantics. Publish compiler and website status at the coverage
  the gates verify.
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
- Generated Go runtime round trips: the 21-file switch/runtime corpus now
  imports and checks after recovering indexed vector operations and complete
  recursive cleanup. Native pointer integers recover as `usize` rather than
  opaque foreign aliases, so the repeated Go export compiles. Imported enum member
  references now survive the repeated export and recovery through full
  qualified type lookup. Automatic vector cleanup no longer grows across
  generated unused-local guards; explicit resets observed by return expressions
  retain their order. Typed and inferred generated temporary declarations use
  the same recovery rules. Dependent captures require complete use and ordered
  evaluation proofs, including address checks and repeated bounds. All 21 modules
  reproduce their source, checked IR and generated Go after repeated conversion;
  retained captures have stable local names and repeated pointer checks keep the
  first nil failure. Other source fixpoints still need mutable binding forms,
  data-string declarations and range binder normalization. Preserve
  checked widths, nominal identities and evaluation order in each recovery.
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
- `c2zi` corpus: 16 of the 31 c2go test programs import and pass the C and
  native routes, 15 of them also pass the Go route; the engine route rejects
  libc imports by design. The remaining gaps are ranked in
  `work/c2zi/next-corpus/README.md`. Test: `make check CHECK_FILTER=c_roundtrip`.
- C converter fixpoint: extend the second-conversion source, checked IR and
  optimized LIR gate in `tests/roundtrip_ir.zi` to the remaining supported
  pointer, record and library fixtures. Recover complete typed call and
  storage structure while preserving effects, widths and declaration identity,
  without changing inlining limits. Enable
  `fixpoint = true` only after all three comparisons pass in
  `tests/c_roundtrip_cases.zi`; test with `make check CHECK_FILTER=c_roundtrip`.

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
