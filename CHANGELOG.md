# Changelog

## [Unreleased]

- Remove TypeScript source export (`zi2ts`, `build --target=ts`), its bootstrap
  seed and exporter/round-trip checks. Retain the TSX input frontend until
  app migrations remove its screen and component-adapter callers.

- Remove C source conversion (`c2zi`, `c2go`, `go2c`) and its dedicated
  round-trip suite. Retain Ziran-to-C compilation used by the applications.

- Remove the compiler-learning commands, automatic native-build corpus, offline
  teacher and training pipeline. Keep the existing deterministic multiplication,
  block-layout and inlining policies directly in their compiler passes.

- Reuse identical immutable native host string results across interleaved
  calls, preserving older views without exhausting retained bytes or pointer slots.

- Native encoders share typed register validation and aggregate construction;
  ARM encoders also share their function, block and instruction traversal.
  Target checks, emitted bytes, diagnostic locations and work counts remain
  equivalent, with 91 fewer maintained compiler lines.

- Go re-import preserves C callback declaration identity across module
  boundaries and program exports, including lowercase external symbols.
  Callback names stay stable when recovered functions are retained for Go.
  C re-import escapes external symbols that collide with Ziran names while
  preserving their linker spelling and retained module identities.

- Compiler source and type parsing share quote and delimiter scans. Quoted
  parentheses and directive markers in generic value arguments retain their
  literal meaning during type rewriting and record-field parsing.

- Bootstrap proofs validate the published manifest layout, without unlisted
  dependency headers masking missing include paths in seed consumers.

- Go re-import recovers C callback signatures that accept or return other
  callbacks, validating their C ABI declarations and Go conversions.

- Compiler fixed storage shares one generic array wrapper instead of 159
  repeated records. Cross-module generic applications compare checked value
  arguments as values; C foreign prototypes use their resolved IR types.

- Go source exports preserve raw C function addresses for foreign procedure
  values and reuse the canonical cgo callback entry for bound program exports,
  including re-exports and global initializers.

- Guarded body checking consumes validated procedure-attribute evidence under
  its exact source conditions and declaration context. ABI, effect and
  resource obligations retain their independent pending checks.

- Native C procedure values resolve qualified foreign imports through the
  shared signature checker. Entry linking preserves their declarations and
  re-export paths while removing callbacks used only by unreachable bodies.

- Compiler runtime bindings share compatible signatures and canonical IR types.
  ARM encoders share their measure/write lifecycle; native encoders use one
  result record and machine stages share one empty-diagnostic constructor.
  C callback names use the shared foreign-binding resolver, including imports.
  Generated C shares platform-specific symbol spelling through one macro.

- Native foreign calls use the shared visibility and ambiguity resolver for
  local and imported names. Guarded calls and procedure values also reject
  overlapping foreign aliases before argument types can select a signature.
  Disjoint source conditions and repeated paths to one declaration remain valid.

- Parameter, vector, print and SIMD metadata share one IR definition across
  checking, native lowering and source exporters. Parameter access and the
  depth-first expression walker also have one shared implementation.

- Internal guarded lookup gives ordinary procedures precedence over foreign
  declarations under their exact source conditions, including imported names,
  procedure values and loaded-file visibility. Foreign ABI and effect proofs
  remain separate work; complete checked-source export is unfinished.

- SHA-256 expands its scheduled scalar assembly at compile time from one round
  description, preserving the original assembly bytes. Native encoders and
  machine verifiers share type-layout, scalar and relocation rules. Together
  these changes remove 3,755 maintained compiler source lines.

- Internal guarded checking binds program-export directives in captured reader
  order, preserving conditional alternatives and rejecting dangling or
  overlapping exports and loaded-file boundary crossings. This remains
  provisional source evidence; complete checked-source export is unfinished.

- Native and internal guarded checking compare captured procedure parameter
  syntax for duplicate overload declarations, including unused and inactive
  declarations. Parameter names remain significant; outer defaults and `using`
  do not distinguish overloads. Guarded export directives retain their symbol
  and condition as unresolved declaration evidence. Complete guarded source
  export remains unfinished.

- Internal source-only module loading preserves supplied literal arguments
  without configuring or type-checking unreachable instances. Guarded
  checking admits and binds arguments as import reachability grows, including
  cycles, and distinguishes invalid environments from omitted defaults.
  Checked floating constants retain declared precision through casts and
  comparisons. Complete guarded source export remains unfinished.

- Internal source capture preserves physical statement and record/enum member
  positions through blank lines, comments and conditional members in native
  and source-only parsing. Guarded `#assert` shares `#if` integer truth
  conversion and retains passing and failing configuration regions.

- Internal source-only import loading captures all conditional declarations,
  records, procedure bodies and loaded files without selecting build branches
  or executing assertions. Guarded checking admits those expressions under
  module availability. Inline modules and generated file-scope inserts require
  independent expansion and report an explicit diagnostic on this path;
  complete guarded source export remains unfinished.

- Internal guarded condition analysis and import reachability grow together
  from explicit inputs. Conditions retain their checked true and false regions;
  additional import paths revisit only newly available regions, including cycles.
  Imported declarations, bodies and assertions inherit module availability.
  Complete guarded source export remains unfinished.

- Internal guarded enum evaluation shares the native enum grammar and checked
  signed-64 arithmetic, including intermediate overflow, division and shift
  rules. Earlier-member references retain their availability guards; implicit
  flag members use checked left shifts. Complete enum value evidence is reused
  across lookups. Enum attributes retain their independent pending checks.

- Internal guarded-source analysis visits unused file-scope declarations and
  procedure roots, including inactive platform branches. Declaration evidence
  retains constants, record fields, enum values, defaults, namespace targets
  and assertion outcomes separately from body work. Generic declarations,
  overload validity and resource-bearing global
  storage retain their unresolved checks; an empty body worklist cannot
  certify a module. Canonical default enum and flag layouts now match the
  native compiler's `s64` backing.

- Internal guarded-source analysis validates procedure bodies with plain
  scalar, record, union, enum and fixed-array storage, including instantiated
  generics, recursive direct calls and deferred cleanup. Guarded field types
  determine which configurations need borrowing or resource cleanup. Checked
  writable access paths validate nested field and array-element mutations.
  Body, mutation and plain-storage obligations discharge only under the proved
  guards; pointer-bearing aggregates, borrowed or owned storage, foreign and
  indirect calls retain their pending checks. Indexing keeps the source's
  runtime check policy; complete guarded source export remains unfinished.

- Native TypeScript module constants retain checked build guards and their
  aliases across imports. Boolean comparisons compose with native build
  conditions, and `nativeDefined` retains its boolean type in constants.
  Runtime values still cannot enter a compile-time guard.

- Internal guarded-source analysis retains canonical size, alignment and field
  offsets for each configuration of concrete records, unions, enums, arrays
  and generic applications. Capacity arithmetic retains guarded alternatives
  and rejects invalid bounds and overflowing layouts. Typed layout requests
  distinguish storage and `size_of` from callable captures, foreign ABI and
  reflection; canonical evidence leaves those obligations intact and does
  not fold backend-dependent runtime `size_of` expressions.

- Native return-path checking follows reachable statement edges after cleanup
  expansion. Aborting cleanup before a loop exit and unreachable breaks no
  longer cause false missing-return errors; reachable fallthrough still fails.
  Named loops keep their condition on the loop edge, evaluated once per test,
  while the scoped condition binding remains available in the body. The Go
  importer restores that binding and labeled exits from exported loops,
  including conditions with staged calls.

- Native `#reads` callback checking follows local definitions through branch
  joins and loop backedges. Complete overwrites and iteration-local resets
  remove old aliases; surviving copies, returned aliases and byte writes
  still reject the read-only contract.

- Internal guarded-source callback analysis follows deferred cleanup at scope
  exits, returns, loop transfers and case fallthrough. Cleanup runs in reverse
  registration order, observes aliases at the exit and keeps each continuation
  separate. Return values are checked before cleanup; aborted paths do not run
  remaining cleanup. Result-exit checking follows cleanup execution, accepting
  aborting or diverging cleanup while still rejecting any reachable path that
  falls through without a required return value.

- Internal guarded-source callback analysis tracks protected inputs through
  branches and loops, including alias updates and iteration-local resets.

- Internal guarded-source analysis preserves integer build conditions and
  `#defined` values. Authored procedure returns retain compile-time conditional
  expressions with the optional separator before `else`, including nested arms.

- Native TypeScript source and API declarations preserve named owned and scoped
  callable applications, including qualified generic names. Saved IR retains
  and checks each alias's application against its concrete callable ABI.
  Current public IR is format 90 and checked snapshots use revision 9.

- Native TypeScript preserves generic owned-capture bounds in declarations and
  exported source, including forwarding through generic record applications.
  Recursive constraints retain type arguments, recognize owned storage and
  reject borrowed captures without widening the native contract. Callbacks
  register their private environments and generated references in the callback
  declaration's scope, including file-level initializers and specializations
  that capture owned Vec values.

- Native TypeScript source export reconstructs concrete owned and scoped
  callbacks from checked capture environments, including nested callbacks,
  record snapshots and scoped pointer updates. Saved IR marks generated
  callable ABI signatures so source export omits internal state declarations.

- Native TypeScript source export retains generic procedure literals and their
  nested capture bindings as typed arrows. Re-import preserves owned snapshots,
  scoped updates and captured names that require TypeScript renaming. Numeric
  generic contracts accept contextual integer literals in arithmetic and
  compound assignments without widening their native result type.
- Generic contracts retain nested callback bodies, lexical captures and their
  ownership obligations. TypeScript API declarations preserve numeric bounds
  inferred inside callbacks, including nested owned callbacks and scoped
  updates. Projection rejects borrowed captures and writes to owned snapshots.
- Procedure literals inside polymorphic procedures inherit their enclosing
  type bindings. Each specialization has its own checked callback body,
  capture environment and cleanup, including nested literals and parameter
  defaults. Saved IR retains and validates the symbolic literal relationships.
- File-scope initializers accept procedure literals, including multiline bodies
  and literals inside aggregate initializers. Generated invokes retain the same
  identity and callable checks as procedure-body literals.
- Inferred native record fields and procedure results retain their declaring
  type when its name is private or shadowed in the caller. Checked nominal
  references survive specialization, entry linking and saved IR without
  exporting private names. Declaration-side lookup keeps its source file
  when companion files contain colliding private type names.
- Native TypeScript imports project the requested bindings and checked
  signature dependencies. Namespace member paths retain requester visibility
  through native re-exports; namespace escape and reflection request the full
  visible API. Unrelated unsupported declarations no longer block an import,
  while requested unsupported dependencies still report an error.
- Entry linking retains the modules on used namespace alias paths, including
  modules that contain only imports, so the copied imports remain resolvable
  in C, Go and portable output.
- Native generic defaults retain their declaration's type bindings through
  specialization and saved IR, including casts, size queries and record
  initializers. Every instantiated default is checked even when callers supply
  the argument; only omitted arguments evaluate it. Moved generic bodies keep
  the identities of private and imported constants. Go emits typed null pointer
  casts directly.
- The provisional source checker retains immutable generic procedure instances
  for body types, locals, defaults and scalar proof unfolding. Lexical contexts
  distinguish nested procedure values and callback evidence across type
  arguments and build conditions; repeated queries reuse the same instances.
  Invalid instantiated bodies and runtime captures are rejected, while
  unresolved types and semantic publication obligations remain pending.
- The provisional source proof checker projects explicitly unfolded scalar
  procedures from captured, typed source, including acyclic calls, named and
  default arguments, local assignments, lexical blocks and conditional returns.
  It checks every available statement for unsupported effects and retains
  build conditions, certificate permissions and pending publication work.
  Constant casts preserve signed bits and normalize numeric Boolean values;
  constant-looking expressions cannot hide evaluated calls or storage reads.
- The provisional source checker retains typed invocation arguments in
  evaluation order, with named parameter slots, declaring-module defaults,
  caller locations and build conditions. Generic calls retain their own
  instantiated signatures; abstract calls keep unresolved mapping constraints.
  Repeated queries reuse identical invocation facts without treating a typed
  call as executed or discharging its semantic and proof obligations.
- Parser caches retain authored syntax in a private payload, preserving source
  graphs of imported modules across cold and warm builds.
- Register allocation uses sorted position lookups for required uses and
  interval splits, and limits split-boundary scans to the current block.
- x86 relocation validation reuses the current function owner for prologue
  fields instead of repeatedly searching every function.
- The provisional source checker validates `use` and `rewrite` dependencies
  universally before substituting typed arguments, preserving certificate-module
  visibility and theorem-parameter scope. Cycles fail; guarded and exhausted
  checks keep their pending work. Explicit kernel constant normalization aligns
  literal applications while retaining symbolic equality sides for rewriting.
- The provisional source checker binds proof certificates through visible theorem
  identities and checks typed scalar propositions with the existing kernel
  under each build condition. Overlapping certificates fail; unsupported or
  exhausted checks remain pending, with publication obligations retained.
- The guarded source checker binds theorem parameters in their own law
  scope. Universal Boolean values stay in typed propositions and cannot
  become assumed build conditions; proof obligations remain explicit.
- Guarded source assertion checking retains passing and failing build
  conditions with their original diagnostics. Source capture keeps each
  `#run` operand; unchecked execution requests remain pending semantic work.
- The guarded source checker resolves law identities separately from ordinary
  declarations, preserving import visibility, conditional shadowing and
  ambiguity through cyclic re-exports and qualified import chains.
- Source graph capture preserves all eight law kinds, waiver reasons,
  quantified domains and proof steps across build branches. Copy and private
  codec validation enforce their storage ownership and expression shapes.
- ARMv7 and AArch64 ELF writers share static segment and startup-size
  planning, with their target headers, runtime code and relocation encodings.
- Source graph capture preserves `#assert` conditions and diagnostic messages
  in every build branch. Syntax and codec validation reject incomplete
  assertions and diagnostic data attached to other declaration kinds.
- Register allocation propagates liveness through predecessor queues, reusing
  queue storage across functions. The independent allocated-code verifier
  visits pending blocks through an ordered queue that preserves diagnostic
  order, avoiding repeated whole-function scans on backward edges. Successful
  indirect-call fuel proofs are reused across calls without changing the
  first failing diagnostic.
  Functions without virtual values skip liveness construction; functions
  with a validated fuel check in every block avoid cycle-search scratch.
- Native encoders measure compact function records directly and share layout
  preparation, offset agreement and owner lifecycle helpers. x86-64 stores
  inline-assembly unwind metadata only for functions that use it, preserving
  deterministic machine code and Windows unwind records.

- C recovery restores private calls only after matching the typed inlined
  body, local declarations, return paths and complete result uses. Argument
  effects and volatile reads retain their order; staged pointer stores and
  default-only switches remain stable through source and IR round trips.
- C recovery keeps storage before procedures, preserves typed pointer offsets,
  and uses stable scalar update forms. Binary32 constants retain rounding at
  each cast and signed zero across repeated conversion.
- TypeScript native-width division and remainder preserve caught zero-divisor
  `RangeError` completions across modules and callbacks, including `finally`
  overrides and pending errors that survive collection.
- Native x86-64 Linux ELF and Windows PE implement `guest_process.Fail`
  directly, validating checked strings, preserving buffered stdout, writing
  the complete message to stderr and terminating with the requested status.
- Native executable containers reuse the encoder's global offsets for direct
  address lookup instead of repeated prefix scans. ARM ELF containers consume
  the shared machine image without allocating a second function-extents table;
  all native containers share global layout validation and initialization.
- Native encoders share image section construction and reuse measured layout
  storage. The x86-64, AArch64 and ARMv7 paths publish one code buffer, transfer
  instruction and block offsets, and reuse their source-relocation lookup,
  avoiding redundant allocations and whole-buffer copies.
- Native callback values round-trip through TypeScript, including nested
  signatures, arguments, results, record and fixed-array fields, and void
  calls. Callback families preserve recoverable exception completions; checked
  shift traps cannot be intercepted through a callback. Private procedure emission
  follows a stable traversal of the exported value graph.
- TypeScript round trips preserve checked left and right shifts at every
  native integer width. Recovery proves the complete shift helper and its
  uses before restoring the native operation, retaining invalid-count traps,
  signed right shifts and wrapping left shifts.
- C recovery uses implicit zero initialization consistently for locals and
  staged values, including constants that become zero after integer casts.
  Floating zero comparisons retain floating literals across conversion.
- Native C integer literals retain their checked widths, including unsigned
  32-bit values and signed minima. C recovery folds private scalar captures
  through complete conditional values without moving effects or
  short-circuited reads.
- C recovery lowers enum members as typed integer values and evaluates constant
  casts at each checked width, preserving signed limits, unsigned wraparound
  and value-changing intermediate conversions through repeated C conversion.
- Compiler sources are grouped by phase, language and CPU under
  `cmd/compiler/`, with explicit file imports and matching bootstrap metadata.
  Module filenames no longer repeat the `compiler_` prefix.
- Native compiler commands publish complete executable replacements atomically,
  preserving running readers during rebuilds and the prior executable after a
  failed link.

- Local `NAME :: value` declarations retain their compile-time identity through
  parsing, guarded authored checking, saved IR, and native targets. Scalar and
  aggregate values respect lexical scope, reject mutation and runtime inputs,
  and require no runtime declaration storage.
- TypeScript export preserves inline record and fixed-array types through
  checked initialization. Nested array literals preserve their initializer
  context and acquire unresolved field types during semantic checking.
- Go recovery restores fixed-array construction inside short-circuit operands
  without moving initialization outside its selected branch.

- Authored assignment checking retains guarded mutation obligations for plain,
  compound and deferred writes, including each checked destination and span.
  These obligations remain pending until effects and ownership are proved.
- Managed TypeScript retains native Promise handles in locals, captures,
  parameters and returns, including nullable handles. Returning a Promise from
  an async function adopts its fulfillment or rejection through queued jobs;
  self-resolution rejects with a TypeError object.
- Generated TypeScript helpers share ordinary body rendering and source maps.
  Checked calls and captured reads stay inside selected conditional operands
  and repeat when loop conditions are evaluated.
- Managed TypeScript binds supplied callbacks and scalar parameters correctly,
  applies defaults lazily for missing or undefined arguments, and initializes
  captured parameter cells in order. Class and async parameters share this
  behavior; async initializer failures reject their promise.
- Managed rest parameters collect remaining arguments into a fresh rooted
  array, including captured arrays, callbacks, class and async parameters.
- Managed string addition joins rooted UTF-16 operands in evaluation order.
- Go output uses the same enum type spelling at declarations and uses,
  including private generated TypeScript module state.
- Selected managed TypeScript entries initialize closure-only modules after
  host binding, preserving startup through saved IR and Go output.
- C recovery preserves small-integer promotions through wrapping arithmetic
  and repeated conversion, retaining value-changing intermediate casts.
- Typed scalar constants retain their casts and widths inside functions,
  arrays and scalar re-exports. Representable nonzero subnormal constants
  remain valid, and literal float casts retain shared constant tables.
- C recovery keeps double-literal widths and folds adjacent call captures
  only where C guarantees their evaluation order. Float truncation now
  requires identical source, checked IR and optimized IR after conversion.
- Native C headers emit checked scalar constants with their integer widths,
  narrowing and exact float values, including signed zero. Literal boolean
  declarations remain available in native headers and saved IR.
- C recovery preserves first-operand captures before short-circuited effects
  and folds redundant zeroed array-result storage into its initialization.
  Operand-order, inline-linkage and range-latch fixtures now require identical
  source, checked IR and optimized IR on repeated conversion.
- Generated Go runtime modules recover stable capture bindings across repeated
  conversions. Redundant pointer checks fold only after an immutable capture
  has already passed its first nil check.
- Go recovery preserves evaluation order through previously substituted
  aliases and keeps compound-assignment operands after preceding captured calls.
  Conditional values retain their checked widths, numeric boolean conversions
  and negated returns recover without changing the exported Go.
  Conditional and short-circuit arms share checked vector-operation recovery.
- Go recovery indexes local address escapes and closure uses once during its
  existing name scan instead of rescanning the package for each stable read.
- Go recovery removes dependent captures only after checking every use and
  preserving calls, branch boundaries, bounds checks and nil-pointer failures.
  Recovered pointer views group casts before their slice bounds.
- Go recovery handles both forms of generated temporary declarations through
  the same checked recovery rules, preserving captured reads before calls that
  can change their values.
- Native TypeScript checker views include scalar overload descriptors for
  symbolic calls into Ziran modules, including renamed and open imports.
  Package members remain visible only to callers in the same package;
  incomplete groups and declarations without native implementations are rejected.
- Go recovery recognizes automatic vector cleanup across generated unused-local
  guards, preventing extra cleanup calls on repeated conversions. Explicit
  cleanup remains before return expressions that can observe the reset.
- Native C and Go exports resolve imported enum members through their full
  qualified type identity, including public re-exports. Unique enum values
  retain named constants when exported and recovered again instead of
  becoming numeric casts.
- Go type switches preserve each clause's checked binding, evaluate the guard
  once and retain loop transfers. Generated pointer bridges and complete raw
  pointer slice views recover their native operations. Erased vector, option
  and result arguments distinguish `void` from byte types by their original
  specialization identity while retaining nominal names and import qualifiers.
  Indexed vector operations and complete recursive generated cleanup recover
  their checked operations, including empty loops inside nested records.
  Generated pointer integers recover their native width instead of creating
  opaque aliases that break the following Go export. Generated scalar adapters
  retain explicit casts for stable array indexing and preserve narrowing before
  pointer conversions.
- TypeScript round trips preserve required scalar overloads with multiple
  arguments, open imports and package visibility. Selected nested and
  interleaved loads retain their companion paths, declaration order and
  private names through source export and saved IR, including empty companions.
  The checked `.zir` format is now 83. Generic forwarding retains the overload
  constraints and native scalar widths through multiple calls and recursive
  dependencies. Native checker declarations expose the selected overload
  member without changing grouped public signatures. CLI and browser
  conversion preserve the same companion files and source maps;
  unrepresentable forwarded dependencies report a named export gap.
  Native C and Go calls and procedure values retain file-private import scope,
  including inlined C bodies and saved IR.
- C recovery preserves second-conversion source and checked/optimized IR for
  twelve more existing fixtures, including byte text views, nested arrays,
  cross-unit mutable data, float conversions, compact branches and constant
  shifts. Literal integer cast chains retain every narrowing conversion that
  changes the value. Generated materializations recover their value operations
  and complete scalar conditional chains without changing evaluation order.
  Range binders avoid the reserved `it_index` name,
  and initialization proofs continue to reject partial writes and self-reads.
  Compound global initializers fold negated integer casts before C and Go
  emission, including wrapped signed byte values. Integer zero negations,
  float32 underflow with signed zero and generated unused-local discards
  recover stably on repeated conversions.
- The provisional authored condition checker retains every OS, CPU and target
  alternative and resolves contextual enum comparisons in either operand order.
  Guarded imports wait only when they can supply the queried name. Qualified
  source lookups follow visible `using` re-exports while ordinary open imports
  remain local to their importing module.
- Authored source capture preserves multiline procedure and assembly-attribute
  text, top-level return value lists and open comma imports. The provisional
  body checker checks guarded multiple returns and same-module result forwarding.
  Generic record fields and compound values bind their captured arguments per
  instantiation, including nested types and compile-time value parameters.
  TextView checks captured byte, string and owned Text types while retaining
  borrow obligations; procedure slots accept null assignments and symmetric
  pointer and procedure comparisons. BuilderPrint checks guarded imported and
  local Append overloads with the shared format scanner; intrinsic format
  dependencies are captured from inactive bodies as well. Open imports expose
  declarations without adding an implicit module alias. Typed array literals
  capture their final element count in the authored type. VecFree, VecSlice and
  BuilderAppend check captured vector identities, places and argument types,
  retaining mutation and borrow obligations. Local result destructuring binds
  each captured ordinal, checks discarded results and enforces tuple arity.
  Record applications check parameter counts, type/value argument kinds and
  compile-time value ranges before constructing a per-instance type. Record
  compounds check omitted field types and guarded duplicate names and reject
  unsupported field defaults. Omitted call arguments resolve and check their
  defaults in the declaring module rather than a parameter or caller scope. Record
  initializers check each guarded field alternative, select positional fields
  from each active layout, and reject mixed named and positional forms. Body
  obligations retain a consistent module-instance and procedure identity, including
  named procedure values passed as callbacks. Referenced-body flow traversal
  follows those guarded identities without discharging ownership or cleanup work. File-scope
  using declarations resolve guarded enum members from captured namespaces. Caller-location
  defaults retain their call-site module and span separately from declaration lookup,
  with checked builtin fields and inferred location parameter types. Standard callable
  wrappers check procedure-literal signatures and calls while retaining capture
  lifetime, layout and cleanup work. Standard vectors support checked indexing
  and slices while keeping bounds and borrow obligations and private storage. Vector
  push, capacity, resize, clear and swap operations check element and place types
  while retaining mutation and element-default work. Opened record namespaces
  distinguish different runtime bindings and nested paths. Generic member accesses
  retain named field type projections and explicit requirements for later checking.
  Collection loops share element typing for arrays, slices, string bytes and vectors,
  with vector and pointer iteration retaining borrow work.
  Range cursors share the checked bound type and resolve bounds in the header scope.
  Calls rank overloads by checked argument types under each guard and retain selected
  targets, with named/default arguments checked after selection. BuilderFinish checks
  byte-vector storage and contextual owned Text results while retaining mutation work.
  Runtime integer conditionals check each arm against the required integer type
  without inventing a compile-time value; arithmetic retains explicit range work.
  Generic callback calls retain guarded argument types, constant arguments and
  source-bound result projections while leaving invocation requirements unresolved.
  Direct generic calls infer type bindings separately for each call and guard,
  substitute parameter and result shapes, and retain body and lifetime work.
  Authored capture preserves bare comma-separated multiple-result signatures.
  Nested generic assignments retain constructor and nominal identity checks before
  recording their remaining substitution requirements.
  Scalar intrinsics preserve checked operation identities, enforce exact operand
  kinds and respect guarded source declarations that shadow their short names.
  The identifier `z` follows ordinary binding rules in authored bodies.
  Stored record shapes validate omitted nested fields and default-initialized
  locals, rejecting recursive value layouts while retaining layout obligations.
  Referenced procedures validate every parameter default in its declaration
  scope, including defaults bypassed by explicit arguments.
  Referenced value-returning bodies reject fallthrough, and complete enum
  matches check every guarded member before removing an unmatched path.
  Generic compound defaults retain initializer requirements and named or
  positional field projections until their abstract type is resolved.
  Enum duplicate labels use member identity without claiming distinct backing
  values. C and Go preserve ordered comparisons when case values overlap.
  Source constant terms fold defined 8-, 16-, 32- and 64-bit integer operations
  with the native wrapping rules; runtime traps remain typed operations.
  Source body checks enforce `#must` result use and check both operands and
  alternatives of runtime expressions. Scalar cases retain ordered comparisons,
  including overlapping labels and runtime selectors.
  Record and fixed-array constants retain typed aggregate values, guarded field
  identities and zero-filled suffixes; safe field and index projections fold
  without treating mutable values or out-of-bounds accesses as constants.
- Native generic record constants validate their initializer operands separately
  from parser nodes left by the type application.
- Typed local `using` declarations preserve `only`, `except` and `map` filters
  through checking and saved-IR generic specialization. Authored capture retains
  local and file-scope filters and checks their guarded namespace bindings.
  The checked `.zir` format is now 82.
  Captured constant strings retain their decoded byte counts through guarded
  aliases and aggregate projections; mutable string counts stay runtime values.
  Authored checking validates source pool storage, declaration ownership and
  cross-pool graph cycles before binding names or checking bodies.
  Concrete `using` parameters open guarded record members in their procedure
  scope; abstract namespaces keep the requested body pending. Referenced-body
  reports check ordinary `#must`, `#inline` and `#cold` procedure markers and
  retain proof for each declaration and guard, leaving other attributes pending.
  Concrete enum casts check numeric, Boolean and enum operands from source;
  generic casts retain their constraints. Native integer-to-Boolean conversions
  compare the complete value with zero, including enum backing values.
  Referenced-body reports also check concrete scalar C foreign declarations
  against their captured library, signature and source visibility; host bindings,
  layout and ownership effects remain separate pending work.
  Source procedure types retain their `#reads` and `#c_call` qualifiers in
  signatures, callback assignments and casts, including conditional foreign
  backends. Ordinary functions can acquire a callback type with the ABI,
  capture and effect checks still pending. Boolean casts accept numeric source
  values; native Boolean-to-float casts produce zero or one, and float-to-Boolean
  casts compare against zero, preserving signed-zero and NaN behavior.
  Private checked-module snapshots retain derived global bindings, moves and
  owned text results for C and Go emission after restoring the module graph.
  Public `.zir` interchange and parser-cache records keep their existing format.
  Referenced source-body reports record validated procedure-type qualifier
  evidence in its exact lexical context, retaining layout, capture and effect
  obligations. Known Boolean and integer casts remain concrete in source
  conditions and constant return values; symbolic numeric casts stay pending.
  Runtime integer expressions check their operands in the required numeric
  context without retaining a duplicate result constraint. Overflow and
  unsigned-negative diagnostics, plus unresolved generic constraints, remain.
  Referenced source bodies check raw procedure values for outer runtime
  captures, retaining the construction site and availability guard. Indirect,
  nested and generic cases keep their unresolved capture and effect work.
  Source `#reads` callback reports follow guarded lexical aliases and check
  protected string and byte inputs for retention and writes. Aggregate, call,
  ABI, generic and unsupported flow cases retain their unresolved effect work.
  Integer range checks follow each available constant choice without selecting
  a configuration. Nonnegative literal bitwise operations fold exactly;
  symbolic values and native-width limits retain their constraints.
- The checked-module cache reuses ordinary checked bodies across builds,
  invalidates consumers when imported interfaces change, and preserves eligible
  consumers after dependency body edits. Current imports, specializations and
  global checks remain part of every build. `ZIRAN_CHECKED_CACHE=0` disables
  body reuse separately from the parse cache.
  Private projected foreign imports survive body restore, and freshly parsed
  inferred interfaces can key eligible consumers. Modules whose linked `#ifx`
  expressions change their bodies are checked again, preventing stale branches
  after dependency body edits. Foreign lookup shares the generation-tracked
  symbol cache. On Alpha, warm checking of `cmd/zi2c.zi` fell from 296 to
  193 ms; empty-cache checking rose from 584 to 617 ms. Raw paired samples
  are retained in `bench/results/checked-cache-alpha-2026-12-03.json`.
  Cache writes hash their existing output blocks without rereading the file,
  and buffered single-byte IR integers decode directly. Payload verification
  and malformed-input diagnostics are preserved. A further paired Alpha run
  reduced warm checking from 193.6 to 181.7 ms; raw samples are retained in
  `bench/results/cache-io-alpha-2026-12-03.json`.
- The local check table no longer counts an unused empty entry as a test.
- Regenerating unchanged instruction-engine C preserves its renaming header
  and compiled objects. Engine objects track their C and header dependencies
  so source and header changes still rebuild every affected object.
- Native TypeScript source export and re-import preserve single-argument scalar
  overload groups and the selected member of concrete calls. Symbolic generic
  calls preserve the complete visible group with a common result type;
  incomplete or reordered descriptor lists are rejected.
- C conversion keeps integral literal casts, generated scalar loop steps,
  named range transfers and generated case chains stable on a second conversion.
  Standalone generated executables omit unreferenced private functions. The loop
  and condition examples require identical recovered source, checked IR and
  optimized LIR on both passes. Generated string length and byte accesses and
  single-use slice copies retain that same fixed point for the array, prime
  and text examples, with native integer casts and live aliases preserved.
  Comparisons between matching narrow integer types retain their operands
  through generated C promotion, including the case-folded text example.
- Native scalar intrinsic lookup respects ordinary import visibility, and `sqrt`
  gives real literals its float64 argument context.
- Native overload selection preserves the selected module when an open import
  and a local procedure share a generated overload name.
- Projects can declare named TypeScript check contexts with separate native
  targets and defines. Every implementation must belong to a checked graph;
  generated editor bindings and TypeScript solution configurations keep each
  context's native types separate and invalidate stale outputs on failure.
- Inactive conditional procedures retain their full brace depth across
  multi-line calls and record literals, preserving following declarations.
- Project inspection uses the pinned saved-IR tool without adding source-root
  arguments that its command does not accept.
- Native TypeScript source export preserves exhaustive-match traps and per-arm
  cleanup, including nested matches and `#through` sequencing.
- Native compiler tool calls use matching boolean, integer and variadic host
  signatures; memory-budget reads pass the required file-open flags.
- Saved IR retains original defer registration scopes and checked statement
  identities. Native TypeScript source export emits lexical `try`/`finally`
  with LIFO cleanup, return evaluation before cleanup and per-iteration cleanup
  before loop advancement, including after saved-module relocation.
- Native TypeScript accepts nullable reference annotations on local bindings,
  preserving null checks, reassignment and ordinary borrow checking.
- Copying records through native pointers preserves the backing lifetimes of
  their text and slice descriptors, including addresses of pointer elements.
- Nullable conditional arguments preserve explicit borrowed callback captures;
  mutation of captured value snapshots remains rejected.
- Lifetime checks distinguish mutable fixed-array slices from immutable
  string-byte views, including slices held in records. Native pointer slots
  retain their pointee's manual storage contract when forwarding views;
  checked stack aliases still cannot escape.
- Converted native TypeScript preserves explicitly authored `NativePtr`
  parameter and result storage views through checked source maps and ZIR
  format 80, including later API declarations and source re-export.
- Generic scalar arithmetic, bitwise operations, shifts and compound
  assignments export through checked TypeScript contracts. Indexed compound
  targets retain single evaluation when re-imported.
- Inferred conditional expressions retain checked nullable native pointer and
  reference types when one branch is `null`.
- Checked generic procedures retain symbolic binder, lexical binding, type,
  call and structural constraint identities in ZIR format 79. API declarations
  and native TypeScript source export use that shared contract; saved modules
  recheck it against their bodies before export. Standard module identities
  survive saved-IR relocation, including canonical `Vec` and `Option` types.
  Concrete calls retain the original generic declaration for source export.
- Native TypeScript API declarations retain generic numeric operand constraints
  and the accepted argument types of scalar overloads with a common result.
- TypeScript projects with a package map retain the injected prelude's checked
  standard-library import resolutions when using an authored tsconfig.
- Project host bindings resolve authored TypeScript provider module names
  through the same checked source origins as entry points.
- Native TypeScript source export handles generic callbacks, mutable field
  constraints, generic record construction and contextual enum members.
  Parenthesized and intersected native constraints re-import through ts2zi.
- Native TypeScript pointer adaptations resolve formal types in the called
  module, including private aliases introduced by converted TypeScript imports.
- Taking the address of a pointer's member preserves the pointer's reference
  type. Explicit and implicit dereferences share lifetime checks; retaining
  local backing storage through a pointer parameter is rejected.
- Generic `nativeZero<T>()` keeps its type binder in generic zero storage,
  including scalar and record specializations.
- Go emission indexes local declarations and their last reads once per
  function, avoiding repeated walks of later expression trees.
- Native TypeScript projection requests constants and enum declarations used
  by imported native signatures, including fixed-array capacities and enum
  namespace activation through visible native re-exports. Native type shadowing
  and file and package visibility apply to these requests.
- TypeScript API and source export recognize addresses of module and
  file-private globals as non-null references, using the called procedure's
  module for imported calls. Nullable pointer values keep their nullability.
- TypeScript conversion keeps the selected package-map snapshot unchanged.
  Generated sources publish their own `package-map.tsv` after native checking,
  so cleaning and repeating a conversion cannot reuse stale prelude paths.
- Declaration `type_of` operands retain structured expression roots through
  checking, expression rewrites and saved IR. ZIR format 78 validates these
  roots without adding runtime evaluation of type operands.
- TypeScript prelude imports honor the project's package map, avoiding
  duplicate standard-library identities when the toolchain and dependency
  graph use different source copies.
- `zi2ts --module` exports pointer code: `NativePtr<T>` storage and casts,
  `NativeRef<T>` or `NativeNullableRef<T>` parameters and results from the
  procedure's null checks, `NativeNullableProcedure<F>` fields,
  `NativeInput<T>` record parameters, generic instances such as `Vec<u8>`,
  overloaded calls, multiple results, default arguments, package import
  spellings and computed constants, keeping named constants by name.
  `--target-os` and `--target-cpu` export a module for another platform, such
  as a web-only host. `--module` selects an exact checked module key or canonical source path,
  rejecting ambiguous matches. It no longer writes
  corrupted import names.
- Native TypeScript adds `NativeNullableRef<T>`,
  `NativeNullableProcedure<F>`, `NativeInput<T>` parameters, non-null
  assertions on native pointer storage, the `nativePtrCast`,
  `nativePtrFromInteger`, `nativePtrAt` and `nativePtrSetAt` contracts,
  `interface … extends NativeZeroInitialized`, module-level string constants
  (multi-line ones as `#string`), 64-bit const-object enums, zero-initialized
  `nativeZero` globals, `void value;`, integer compound assignments and
  `nativeRef<T>(place)`. ts2zi wraps generated lines longer than 3000 bytes,
  lowers `for…of` over stored fixed arrays to Ziran's collection loop, keeps
  literal-only module initializers static and leaves `nativeZero` fields out of
  zero-initialized record literals.
- TypeScript declarations of Ziran modules project pointer fields, globals and
  elements as `NativePtr<T>`, `*void` as `NativePtr<void>`, `#foreign`
  signatures as storage, null-checked pointer parameters and possibly-null
  pointer results as `NativeNullableRef<T>`, and procedure fields as
  `NativeNullableProcedure<F>`.
- Resource-only ZX readers expose verified assets and container identities
  without decoding or executing the instruction payload. They require the
  current container format; executable readers still require current LIR.
- Bootstrap updates reuse the candidate that passed the full checks, removing
  one complete generation pass. A changed candidate is refused before the
  stage-two proof and publication. Publishing leaves identical regular seed
  files untouched, preserving their timestamps and avoiding unnecessary tool
  rebuilds, and closes directory synchronization handles.
- Generic record fields resolve qualified type applications such as
  `Vectors.Vec(T)` through their module imports.
- Native TypeScript generic procedures accept checked callback constraints and
  required mutable record fields. Type parameters remain inferred from native
  arguments, and invalid calls report TypeScript diagnostics at the source.
- `ziran api --typescript --project` includes every TypeScript implementation
  in the package module roots and writes `tsconfig.ziran.json` for the stock
  TypeScript checker. The config includes typed `ziran:contracts` declarations
  and resolves checked native imports.
- The checker structures each function body once per build instead of twice;
  the type-application rewrite no longer parses bodies that nothing reads before
  check_function structures them.
- ts2zi converts the Array.prototype surface: join, concat, slice, sort,
  reverse, splice, flat and reduce. Concatenation, splice and flatten preserve
  holes, sort and reverse mutate in place and return the receiver, splice
  clamps negative and overlong bounds, and reduce throws TypeError on an
  empty array without an initial value. Annotated empty array literals lower
  as managed arrays, join coerces `undefined` and `null` elements like
  JavaScript, and arrays mixing scalar and array element types stay
  ineligible for managed conversion.
- The checker keeps its symbol lookup cache when a statement's file is already
  the selected lookup file, instead of discarding it on every statement, so
  checking a large converted Go program takes about a fifth less time.
- Native Go name collision checks compute each module's readable names once
  instead of reformatting every other function's name per function, so a
  warm zi2c build of a 1,622-function converted Go program takes about 500 ms
  instead of 600 ms; generated C and Go are unchanged.
- zi2c checks modules with many initialized globals much faster: startup
  literal evaluation indexes the defines it has already copied instead of
  scanning them for every global, so c2zi's 20,470-line stdlib.c conversion
  compiles in about 11 s instead of 262 s.
- Converted Go pointer dereferences, field selections, value receivers and array
  indexes emit Go nil/bounds panics across targets. Assignments preserve final
  store checks, nil pointer methods remain callable, and typed nil pointer
  conversions export compilable Go.
- `go2zi --tags` follows Go build-tag parsing, including quoted whitespace
  lists, and preserves the exact selection for dependency and embed queries.
- Native Go conversion embeds checked string and byte-slice asset data, with
  Go pattern selection, independent mutable slices and package initialization
  order. `embed.FS` remains explicitly unsupported pending filesystem APIs.
- Go directory conversion ignores native assembly excluded by the selected
  build profile and Go's ignored-file rules; selected assembly stays rejected.
- c2zi reads character-pointer casts of a `u8` slice's data as the same bytes
  and converts zi2c's `StringView` over such a slice back to `TextView`, binds
  POSIX `write` with `ssize_t` as a pointer-sized signed integer, and treats
  `_Bool` and `bool` as the same type when matching declarations across
  translation units.
- ts2zi evaluates cyclic TypeScript module imports in authored order with live
  bindings allocated first, reporting temporal-dead-zone reads at their
  authored spans; cycles that need native storage keep
  `ts2zi.module.native_cycle`.
- ts2zi stops with `ts2zi.std` naming the missing standard library module
  when it cannot find std, instead of reporting TypeScript name errors.
- Native Go runtime panics inside panic-value `Error`/`String` methods use the
  shared context panic-printing hook and Go fatal messages on every target.
- Native Go 1.26 `new(value)` evaluates the operand once and initializes traced
  storage from its checked value, preserving default types and shallow copies.
- `libziran.a` is built from fat LTO objects that carry machine code next to
  their LTO IR, so programs that link it with `-fno-lto` skip link-time code
  generation and clang can link it; links with LTO behave as before. The check
  suite links its hosts that way and uses about a third less CPU.
- Android's `std/file_tree` selects its `stat` field offsets from
  `--target-cpu` as well as the C architecture define.
- Native Go JSONv2 supports checked field resolution, the core marshal/unmarshal
  and token-stream APIs, ordered options, native reader/writer dispatch,
  base64 bytes and `MarshalJSONTo`/`UnmarshalJSONFrom` methods on all execution
  targets. Managed values remain traced; unsupported JSON APIs, field rules
  and codec boundaries are documented and diagnosed explicitly.
- Android C generation selects the `renameat2` system call number from
  `--target-cpu` as well as the C architecture define, so `std/file` builds
  for Android without an extra `--define`.
- zi2c's build lock uses the real per-platform `O_NOFOLLOW` (Linux previously
  passed `O_NOATIME`, and ARM had no no-follow at all); it stays inherited by
  the compilers it starts. The object store's sweep lock is close-on-exec.
- Native Go `new(T)` uses traced, zero-initialized managed storage, including
  imported private types, pointer-bearing values and zero-size values. Native
  pointer-to-array indexing preserves Go's implicit dereference.
- Native Go imports preserve checked identities for private embedded types,
  including pointer aliases and promoted fields, methods and interfaces across
  dependency packages.
- ts2zi converts the String.prototype surface: charAt, charCodeAt, codePointAt,
  at, indexOf, includes, startsWith, lastIndexOf, endsWith, slice, substring,
  repeat, padStart, padEnd, replace with `$`-pattern substitutions, trim
  variants, toUpperCase/toLowerCase and concat. JavaScript UTF-16 code-unit
  semantics hold over native UTF-8 text, JSON.stringify escapes lone
  surrogates, and `.length` reads the unit count in authored sources.
- Native Go struct descriptors retain exported/embedded flags, unexported
  declaring-package paths and exact raw tags. Builtin errors, fmt wrappers and
  strconv.NumError descriptors carry the same metadata.
- zi2c emits functions with many locals much faster: the unread-local check
  uses one name index per function instead of scanning every expression for
  every local, and tracked locals are looked up through a name index, so a
  function with 16k locals compiles in 1.4 s instead of 6.5 s.
- Go output returns C records by value from foreign calls: the cgo adapter
  declares a C struct with the record's field sequence, checks its size against
  the native result and copies it into the Go record, and go2zi recovers these
  adapters.
- c2zi converts `div`, `ldiv` and `lldiv` with their `div_t` records from system
  headers, plus `getenv`, `rand` and `srand`, and proves scalars written in
  `for (i = A; i < B; ++i)` loops that run at least once.
- Native Go conversion supports named result variables, bare/explicit returns,
  blank results and tuple forwarding, including captured/addressed result cells
  and single-result closures. Named results with defer and generated-Go named
  results retain explicit diagnostics until their return contracts are checked.
- Native Go conversion supports single-threaded `sync.Once.Do` and
  `sync.OnceValue` with traced initializer/cached values, copy/evaluation
  semantics, nil panics, Go 1.27 repanic annotations and
  recursive-initialization deadlock diagnostics.
- c2zi binds glibc's C23 `__isoc23_strto*` redirects, accepts
  `const char **argv` and pointer indexes and `p + e` offsets proved
  non-negative, proves arrays read through a local array of pointers, and
  proves string reads through a successful `fgets` result; `errno`, `strerror`
  and `tmpnam` convert as C calls. The C corpus's argv.c now converts with
  output identical to clang.
- c2zi converts assignment and compound-assignment chains (`a[0] = a[1] = -13`,
  `x <<= y <<= 1`), `*p++ = v`, pointer `++`/`--` on fields and `*p`, writes
  in `if` conditions and `switch` selectors, and nested constant pointer
  offsets; the C corpus's operators.c now converts with output identical to
  clang.
- Native Go slices preserve length, capacity and aliases through nested managed
  values, checked reslicing, append expansion, overlap-safe copy, clear, Clip and
  Grow, with Go 1.27 allocator capacities on 32-bit and 64-bit targets.
- c2zi converts external-linkage `const` globals such as `const Point2 p2[]`,
  pointer `+=`/`-=` by a constant on any side-effect-free place, and proves
  record fields initialized by byte range, including union fields written
  element by element and constant-bounds `for` loops that run at least once.
- Unions with fixed-array and record members, such as C's `float a[2]` or
  `int s[25]` over `unsigned char x[100]`, build for `.zx` (engine, native,
  Wasm) and Go as byte storage sized and aligned to the largest member;
  scalar-only unions keep their previous output, and go2zi recovers the wider
  Go unions.
- c2zi proves more C locals initialized without zero-filling: scalars used only
  through their address, arrays filled by a complete counted `for` loop, record
  locals across loops that never name them, and union reads after writes
  through nested struct members.
- Native Go UTF-8 calls also support backward string decoding, rune counts,
  rune-start byte checks and string/byte-slice validation through the portable
  runtime.
- ts2zi converts an embedded TypeScript prelude with every program: `Number`,
  `JSON`, `Math` and `String` helpers land as plain `ts_prelude_*` Ziran
  modules, managed programs get the closures realm and string builder wraps
  automatically, plain native-string modules keep plain call signatures, and
  authored sources may not use the reserved `ts_prelude_*` module names.
- Plain and browser `ts2zi` conversions embed the prelude standard modules
  beside an adjacent `zi-api`, package-map discovery resolves those prelude
  standard modules, and `zi2zx run` keeps `--module-path` usable next to the
  run subcommand's own options.
- Go output passes C callbacks such as `qsort`'s comparator to C library calls
  as `void *`, so its cgo code compiles under GCC 15's default C23, where
  `int (*)()` declares a function with no parameters.
- `make check` builds the audio codecs offline from pinned, hash-checked sources
  fetched once by `make audio-sources`, so a cold build directory needs network;
  Wine-using checks each run their own prefix and server.
- The package source cache is trimmed to 8 GiB after the idle sweep, least
  recently used checkout first; checkouts in use, with local changes or failing
  validation are kept. Set `ZIRAN_SOURCE_CACHE_MAX_BYTES` in bytes to change that.
- Native Go conversion supports direct `strings.Builder` methods through the
  portable runtime, preserving receiver identity, traced buffers, string views,
  byte counts, nil errors and copy/negative-count/nil-receiver panics.
- Native Go conversion lowers managed maps through the portable runtime,
  including global literals, comma-ok reads, mutation, nil behavior and traced
  key/value range iteration with the same deterministic order across targets.
- Native Go conversion supports integer range loops with typed bounds evaluated
  once, fresh captured variables per iteration and labeled break/continue.
- Native Go maps accept zero-field struct keys and values, including set maps,
  with zero-byte native storage and checked named identity in interfaces.
- Native Go conversion supports multi-value expression and tagless switches,
  preserving ordered case evaluation, fallthrough and nested loop control.

## [0.10.7] - 2026-12-01

- Native Go conversion binds `unicode/utf8.DecodeRuneInString` to the
  portable runtime with exact rune and byte-width results for valid, empty
  and malformed input.
- Native Go conversion supports non-recursive defined function types with
  traced captured environments, checked conversions, methods and named
  interface identity; recursive signatures reject before output is published.

- `--checks` accepts a text view read through an explicit dereference, such as
  `(<<rows[i]).id`, like the same read through automatic dereference.
- Native Go source panics use portable stderr messages and exit status 2 on
  every target, including named values, allocating Error/String methods and
  explicit nested panics while formatting.
- Native Go conversion supports ordered `slices.BinarySearch`, preserving
  duplicate insertion indexes, floating-point NaN ordering and managed string
  targets through the existing runtime.
- Native Go conversion supports `sort.Search` with rooted predicates, exact
  argument order and overflow-safe midpoints, including maximum integer bounds.
- A procedure-typed field or value can be initialized or assigned `null`, as
  it could already be compared with `null`.
- Native Go conversion supports scalar and record slice literals, including
  keyed placement, named slices and empty non-nil slices, with managed backing
  storage retained across allocating element initializers.
- Exported TypeScript `let`, `const` and `var` bindings stay live across
  named imports and static namespace access.
- `ziran fetch`, `lock` and `add` no longer hang when a Git host's SSH port
  never answers: SSH attempts time out after five seconds per address, and
  the rest of the run uses HTTPS for that host.
- Go export preserves left-to-right call argument evaluation when a later
  argument needs a temporary, including calls that return records.
- Go export spells native integer complement with `^`, including target-sized
  integers and constant operands, retaining operand precedence and evaluation.
- TypeScript caller locations use package-relative paths, so the same
  package builds byte-identical bundles under any cache root.
- TypeScript modules written in closure style initialize once in dependency
  order, and a read or write before a binding's declaration throws a catchable
  `ReferenceError`.
- Native Go conversion supports the integer `min` and `max` builtins.
- Native Go conversion supports `slices.BinarySearchFunc`, including
  heterogeneous targets, captured comparators and its `(int, bool)` results.

- `std/go_bits` and `std/go_math` add Go's `math/bits` and `math` for
  converted code. `math` is Go's portable implementation, the code Go runs on
  wasm, and matches it bit for bit: elementary, trigonometric, hyperbolic,
  error, gamma and Bessel functions, `FMA`, `Frexp`/`Ldexp`, rounding and the
  float bit conversions. `bits.Div` and `bits.Rem` panic like Go on a zero
  divisor or an overflowing quotient.
- c2zi converts static locals and static const tables (including records with string fields) to file-private globals, inverts the module startup zi2c and zi2go emit for runtime global initializers, and names anonymous records reached through arrays consistently.

- Native Go executables initialize packages in Go's order: variable
  initializers, then `init` functions, imported packages first, with managed
  package globals in per-session storage.

- `std/go_utf8`, `std/go_unicode` and `std/go_utf16` add Go's `unicode/utf8`,
  `unicode` and `unicode/utf16` for converted code, matching Go 1.27 for every
  rune. Go's predefined category and `White_Space` tables come out range for
  range, `RangeTable` lookups follow Go even on unsorted tables, and the
  slices that `AppendRune`, `Encode` and `Decode` return have Go's
  capacities. `GoSliceGrow` brings Go's `append` growth to any element
  layout, and `strings` now uses these packages for case mapping and spaces.
- c2zi converts strcasestr.
- c2zi converts structs and unions declared inside functions, named or anonymous, to module records named after the function.
- Ziran modules can store types defined in converted TypeScript: `zi-api`
  stages the checked TypeScript dependency on demand.
- The C backend no longer rescans the whole module for every temporary name,
  about 7% less `zi2c` time on large compiles.

- Native Go conversion checks locally available dependencies from their source
  and converts the reached declarations into private Ziran modules; dependency
  initializers and managed package globals are still rejected by name.
- `make check` builds the Go programs of `c_roundtrip` and `go_roundtrip` in a
  few batched Go invocations instead of one per case.

- c2zi converts complete system-header structs the program names, such as struct tm, and gmtime, localtime, mktime and asctime on them; go2zi keeps record pointers passed through void* C ABI slots.
- c2zi converts array fields in record initializers to element-typed, zero-padded array literals.

- A global record initialized by a function call no longer fails with
  "initializer field type mismatch" when the record has a `bool` field.
- Plain TypeScript modules can call closures that another module exports.

- TypeScript modules initialize in import order: top-level statements and
  declarations run once per module after their dependencies, and an uncaught
  throw during initialization reports its authored line and exits with status 1
  on every target.

- Package checkouts share one object store per source, so each pinned revision
  adds only its new objects. An hourly sweep and `ziran pkg cache prune
  [--older-than DAYS] [--dry-run]` remove idle clean checkouts and name any they
  keep, and the script and artifact caches stay within 8 GiB each.

## [0.10.6] - 2026-12-01

- `zi2ts --module NAME` writes a checked module as authored native
  TypeScript that `ts2zi` reads back into the same Ziran: interfaces, `const`
  constants, `NativeArray`, numeric enums, `for` loops and `nativeZero`
  storage, with a named `zir_ts.native_source` error for anything the dialect
  cannot spell yet. `make check` covers its round trip.
- `zi2ts` and `ts2zi` round-trip signed and unsigned 8 to 64-bit integers in
  the native-value subset, preserving overflow and sign.
- Native Go functions and concrete methods preserve several unnamed results,
  ordered evaluation and collector roots through parallel bindings, forwarded
  returns and tuple arguments. Typed packets keep record and array copies safe
  across converted files without changing generated-Go result recovery.

- Programs without TypeScript imports no longer pay for a separate TypeScript
  discovery pass: the compiler reports the TypeScript files native modules
  import during its own load, and `ziran` converts them and runs it once more.

- TypeScript `await` works inside larger expressions: arithmetic, call
  arguments, `&&`, `||`, `??` and `?:`, `throw`, assignments, initializers and
  numeric array literals, keeping JavaScript's evaluation order.

- `std/go_sort` adds Go's `sort` and `slices` sorting on the managed heap:
  `slices.Sort`, `SortFunc`, `SortStableFunc`, `BinarySearch` and
  `BinarySearchFunc`, plus `sort.Slice`, `SliceStable`, `Sort`, `Stable` and
  `Search`. It uses Go 1.27's own pattern-defeating quicksort and
  insertion-block merge sort, so comparators run in the same order, with the
  same arguments, as in Go. Comparators may allocate and collect, and a nil
  one panics only when it is first called.
- c2zi proves record locals initialized field by field: array-field element writes and whole-field memcpy/memset, union reads through another equal-size member, and writes and reads through a pointer to the record or one of its fields held in a local or another local's field.
- go2zi converts `slices.SortFunc`, `SortStableFunc` and `Sort` with managed
  comparators onto the Go sorting runtime.

- TypeScript `await` works inside `finally`: pending returns, rejections, `break`
  and `continue` resume or are overridden as in JavaScript.

- TypeScript `await` works in `if`, `while`, `for` and `do` conditions and in
  `for` initialization and update clauses, including labeled `continue`, with a
  fresh captured `let` binding per iteration.

- Locked package artifact builds no longer fail with "selected toolchain changed
  while the provider ran" when another project's build makes the C compiler
  print notices; the toolchain identity reads only the compiler's standard
  output, and real changes to the pinned toolchain checkout are reported by name.

- Native Go conversion boxes records, arrays and slice views with recursive
  collector metadata. Type assertions preserve dynamic identity and comma-ok
  zero values; nonempty interfaces dispatch checked value, pointer and promoted
  methods and retain method values across frame lifetimes. Generic, variadic and
  multiple-result interface methods, empty record layouts and complex comma-ok
  assignment targets remain unsupported.

- TypeScript `number[]` and `Array<number>` use managed JavaScript arrays.
  Indexed writes, sparse slots, length changes, iteration and spread preserve
  array identity and hole behavior. Invalid lengths throw `RangeError`.
  Supported methods include `at`, `push`, `pop`, `reverse`, `slice`, searches,
  `map`, `filter`, `forEach`, `find`, `findIndex`, `some` and `every`.

- Optimizer passes hand programs to each other in memory instead of encoding
  and decoding them, and the C backend cache scans each source once for
  hazards; both speed up compiles with identical output.

- Native Go source conversion can retain returned, copied, nested and recursive
  closures through collector-traced captures. Bound method values preserve value
  receiver snapshots and pointer receiver identity; address-taken and captured
  range declaration variables get a fresh cell on each iteration. Managed
  formatting and interface argument packs use the Go runtime values layer.
  Generic, variadic and multiple-result closure calls, named closure results,
  managed globals and captured three-clause loop bindings still report
  unsupported diagnostics.
  Ordinary managed library exports require a caller-owned session adapter and
  remain rejected until that adapter is implemented.

- c2zi renames C identifiers that clash with Ziran type spellings and builtins,
  folds sizeof on records and unions to their C layout size, treats whole-object
  memcpy/memset as initialization, and converts ctime.
- The frontend cache hashes each toolchain executable once per build instead of
  on every run, keeping the same cache keys.

- TypeScript `async` functions and arrows convert natively. `await` works as
  a statement, a declaration initializer, an assignment or a returned value,
  including inside `if`, `while`, `for`, `try` and `catch`. Async functions
  return managed promises, suspend at each `await` and resume from the realm's
  microtask queue in order on the engine, native code and Wasm. An unhandled
  rejection ends the run with `Uncaught (in promise)`, the value and status 1.
  An `await` inside `finally`, a condition, a loop header or a larger
  expression is reported by name.
- `make check` runs faster: the Go round trip compares saved-IR Go with the
  source form's instead of rebuilding and rerunning it, both Wasm checks share
  one runtime library build, and lowering looks up string globals and array
  types through indexes.

- Managed TypeScript supports class constructors, inherited and static methods,
  public fields and private field brands. Class instances keep their identity
  through exception handling. Explicit standard `Array` types keep managed
  closure lowering when native declaration projections are present.
- `std/go_strings` and `std/go_strconv` add the `strings` and `strconv`
  functions converted Go code calls, matching Go 1.27 output: search, cut,
  trim, split, join, replace, Go's per-rune case mapping and `EqualFold`,
  `Replacer`, `strings.Builder` as `GoBuilder` with Go's growth and copy
  check, integer and float parsing with `*strconv.NumError`, `Unquote` and
  `IsPrint`. `errors.New` moves to `std/go_errors`, and `go_fmt` formats floats
  and quotes through `std/go_strconv`.
- `ts2zi`, `go2zi` and `c2zi` write `sources.map` version 3 with the authored
  file, line and column of every generated line, so `ziran check` and the other
  tools report converted Go and C at the `.go` or `.c` position, as TypeScript
  already was. Earlier map versions are rejected as `module.converted_manifest`.
- The optimizer's CompactPass deduplicates origins through a hash index instead
  of a quadratic scan, removing most of its time on large bundles.

- Foreign data declarations (`name: T #foreign lib "symbol";`) read C data
  symbols such as `stdout` and `optind` on C, Go and native ZX; the engine and
  Wasm reject them by name. Saved ZIR is format 77.
- c2zi converts references to system-header variables such as `stdin`,
  `stdout`, `stderr` and `optind`.

- Managed TypeScript supports closures: captured `let`, `const` and `var`
  bindings live in collector-traced cells, so counters, per-iteration loop
  bindings, closures in objects and arrays, and recursion through captured
  bindings behave as in JavaScript on the engine, native ZX and Wasm.

- `std/go_runtime_maps` adds Go maps on the managed heap: make, len, lookup,
  assign, delete, clear, clone, copy and insertion-ordered iteration that skips
  entries deleted before they are reached. Keys hash through their type, and
  Go's unhashable-key and nil-map panics are kept. `std/go_errors` adds
  `GoErrorsUnwrap`, `GoErrorsIs`, `GoErrorsAs`, `GoErrorsAsType` and
  `GoErrorsJoin`. `GoSlice` carries Go slices with their capacity across
  `Unwrap() []error`, and `go_fmt` prints maps with keys sorted as Go does.

- `zx2native` names every machine pipeline rejection in words, with the
  procedure and source when known, instead of a numeric `problem=` code.

- Indexing a string through a dereferenced pointer, as in `(<<text)[i]`,
  compiles on C and Go.

- `std/go_runtime_values` adds Go interface and func values on the managed
  heap: registered `GoType` descriptors with one identity per key, `GoAny` and
  `GoIface` values, method tables built on first use, assertions, type
  switches, Go equality and hashing, and `GoFunc` closures with a traced
  environment. `std/go_fmt` adds `GoSprintf`, `GoSprint`, `GoSprintln`,
  `GoErrorf` with `%w` wrapping and `GoErrorsNew` with Go's verbs, flags and
  error forms. Go panics from this layer print Go's message and exit with
  status 2. Collector failures on C and Go now print their message before
  aborting.

- `c2zi` converts C `FILE *` stream code (`fopen`, `tmpfile`, `fputs`, `fgets`,
  `fputc`, `fgetc`, `feof`, `ftell`, `fseek`, `rewind`, `fread`, `fwrite`,
  `fclose` and related calls) to Ziran through an opaque handle.

- C slot null comparisons through a dereferenced slot pointer, and Go records
  whose fields are named like Go packages (`fmt`, `strconv`, `math`,
  `unsafe`), now compile.

- On x86_64 without SHA-NI, the compiler's SHA-256 hashing uses a checked
  assembly path. `ZIRAN_SHA256_PORTABLE=1` selects the portable code and
  `ZIRAN_SHA256_ASM=1` the assembly path; otherwise SHA-NI hardware is used
  when present. Fixes 2 to 6 of the build cache work cut a cold full check on
  Alpha by 15.8% of wall time.

- `ZIRAN_ASM_CHECK` builds skip the differential check for an assembly
  function with a pointer parameter of unknown extent, instead of restoring
  its input from a one-element snapshot and failing.

- `zi2ts --roundtrip` output converts back through `ts2zi` with native value
  storage again; ordinary TypeScript stays managed.

- A managed TypeScript entry is found when a sibling import widens the
  converted source root, as in `ziran bundle --entry entry:main entry.ts`.

- `c2zi` proves initialization through `sprintf`/`snprintf` with format
  arguments, `strto*` end pointers, partially written pointer arrays and
  `zi2c`'s captured record-field writes, and imports `atol`, the `strtol` and
  `strtod` family, `remove` and `rename`.

- Generated cgo bridges pass multi-level pointer arguments to standard C
  functions through `void *`.

- `go2zi`, `ts2zi` and `c2zi` publish through one checker step,
  `ziran check --publish-to OUTPUT`. Each writes a `receipt.json` with
  `schema_version`, `converter` and `sources` in place of `go2zi.json`,
  `c2zi.json` and the converted `manifest.json`, and publication errors use the
  shared `convert.*` codes.

- TypeScript `throw`, `try`, `catch` and `finally` convert natively: thrown
  values keep their identity and authored site, a catch binding holds the
  thrown value, `finally` runs on every exit including `return`, `break` and
  `continue`, and an exception crosses calls and modules on the engine, native
  code and Wasm. An uncaught exception from the selected entry ends the run
  with the authored site, the value and status 1.

- `zi2go` uses checked pointer arithmetic, scaled by the element type, for
  signed and negative pointer subscripts, and generated cgo bridges pass Ziran
  callbacks to C functions such as `qsort`.

- `cast(Callback)null`, a function or a same-signature procedure value
  converts to a procedure type on every target; other procedure casts fail
  with `check.procedure_cast` instead of silently dropping a function body.

- Calls can follow a public module alias of an imported module, as in
  `Outer.Platform.Name()`, including closed `--entry` builds.

- `c2zi` converts pointer subscripts by locals that keep one integer constant
  and callback locals initialised once from a function, so `zi2c` output of
  these programs converts again.

- `go2zi` recovers checked Go receiver methods (value and pointer receivers,
  embedded promotion and method expressions) and slice-based variadic calls,
  keeping exported variadic signatures through checked IR and Go export. The
  ZIR format is 76.

- The browser playground runs managed TypeScript entries: the browser tsgo
  bridge passes the selected bundle entry to `ts2zi`, `main` comes before
  `Answer` when choosing an entry, and managed failures report through the
  browser ZX engine.

- `ts2zi` converts ordinary TypeScript records and object literals to managed
  objects with identity, traced by `std/go_runtime`, and scalar discriminated
  unions, on C, the ZX engine, native ZX and Wasm; `std/typescript_values` and
  `std/typescript_objects` hold the runtime. `ziran` forwards the selected
  `--entry` to `ts2zi`, and an entry signature a managed project cannot call
  fails with `ts2zi.managed.entry_signature` at its authored span.

- Native TypeScript adds `nativeZero<T>()` for checked zero storage (fixed
  arrays, value records, `Vec` and enums with a zero member), `NativePtr<T>`
  for raw pointers with explicit null and guarded typed reads and writes,
  separate from `NativeRef` borrows, and lowers a `try`/`finally` without
  `catch` to native `defer`.

- The checker no longer reads freed memory when it types a call to a foreign
  procedure declared in the calling module.

- Native TypeScript spells compile-time conditions as `nativeDefined("NAME")`,
  `nativeTarget` and `nativeOS`, the program export marker as
  `ProgramExport<typeof Entry, "name">`, and supports numeric enums; namespace
  aliases keep their name in the generated Ziran.

- Native TypeScript lowers inferred module-level `bigint` and number literals,
  such as `const CAP = 64n`, as native constants, and `NativeArray<T, N>`
  takes its length from a literal or a `typeof` constant that tsgo checks,
  with the exact native layout in projections.

- `ts2zi` converts more core TypeScript statements and expressions: 150 of
  2,202 eligible TypeScript conformance cases now pass, up from 71.

- `std/guest_process` `Fail(message, status)` ends the current invocation as a
  failure: runners write the message to standard error and exit with the
  status, embedders read both with `BundleInstanceFailure`, and Wasm hosts
  get a `ZxGuestFailure`. A `HostCall` can end an invocation the same way with
  `HOST_CALL_FAILED`.

- `std/go_runtime` is a precise, nonmoving tracing collector for converted Go
  and TypeScript code. Layouts describe pointer slots, `GoNew`,
  `GoNewElements` and `GoNewUnique` allocate, and frames, handles and static
  regions are the roots. Fatal errors end the program with a fixed message
  through `std/guest_process` `Fail` on the ZX engine, native ZX and Wasm, and
  through `abort` on C and Go.

## [0.10.5] - 2026-12-01

- `ziran update ziran` follows a changed `[toolchain]` ref, such as a move to
  another exact commit or tag, and refreshes only the toolchain entry and its
  checked metadata; package selection stays unchanged. Before, any ref change
  failed with "toolchain update needs a matching ziran.lock".

- Resolving a foreign procedure through imports searches each module once, so
  programs whose modules share deep import graphs no longer take time
  exponential in that depth to compile.

- Native C builds read only the first four bytes of the C compiler executable
  to check its format, the standard file readers append whole chunks instead
  of single bytes, and the native object cache finds recorded files and
  include candidates through a hash index.

- `ziran run` identifies the compiler and the TypeScript tools in its build
  cache key by file identity instead of hashing their contents on every run.

- `go2zi` keeps its `go list` export data under `ziran/go2zi` in the user cache
  directory when every resolved package comes from the standard library or the
  module cache, and lists the packages again when a recorded export file is
  gone.

- The optional Vorbis decoder builds with CMake 4: the fetched libogg and
  libvorbis get a CMake 3.5 policy minimum. Before, `make audio-codecs` failed
  with "Compatibility with CMake < 3.5 has been removed".

- Standalone `ziran bundle`, `build`, `check`, `api` and `ir` accept
  `--package-map FILE` and share that map between TypeScript checking and
  compilation, so a provider-rooted native artifact can build its TSX entry
  through the driver. With `--project` it fails with
  `package.map_with_project`; a missing or unreadable map fails with
  `package.map_missing`. Project commands keep their generated map.

- `ts2zi --fix` proposes checked `nativeSet` and `nativeInit` edits for
  writes to native module variables and for partial native record literals;
  `--write` applies the verified edits to the authored files.

- Native fixed arrays project their element type and literal length without
  a shared alias that could collide with an exported type, and a native
  procedure keeps its callable signature when an exported namespace has the
  same name.

- `ziran ir` saves generic procedures whose record-type parameters come with
  default arguments, and invalid saved IR names the faulty construct at its
  source.

- A ZX export whose parameters or result hold a procedure value fails by
  export and type name, since a host can neither receive nor pass one, and
  every lowered-IR rejection names the procedure, the instruction and the
  problem in words instead of a number.

## [0.10.4] - 2026-12-01

- TypeScript and TSX exports resolve through native `using` facades, including
  transitive and package-scoped re-exports, and generated C headers include
  them. Before, a TypeScript importer could not see a TSX export that a
  native module re-exported.

- TypeScript arithmetic accepts unions whose members are all `bigint` or all
  `number`, such as `slot * 2n + (high ? 1n : 0n)`. Before, the conditional
  failed with `ts2zi.native.mixed_numeric`.

- C builds share compiled objects across output directories through a store
  under `$XDG_CACHE_HOME/ziran/objects`, so identical generated C, such as the
  standard modules most programs reach, compiles once. In a cold run of the
  full check suite about a quarter of object compiles now come from the
  store. `ZIRAN_OBJECT_CACHE_DIR` moves the store and
  `ZIRAN_OBJECT_CACHE_MAX_BYTES` (default 2 GiB) bounds it; an invalid bound
  fails with `zir_c.object_store`. Per-object cache records are no longer
  fsynced, and cache hashing no longer feeds SHA-256 one byte at a time.

## [0.10.3] - 2026-12-01

- TypeScript and TSX checks project the native API visible to each importer.
  Unused file-private imports no longer block conversion when they contain an
  unsupported native type.

- `CPU` has a `.ARMV7` value: `--target-cpu armv7` selects it, an ARMv7 host
  reports it as `Compiler.HostCPU`, std's ARM code paths use it, and the
  Android ARMv7 build passes it. Before, plain Linux ARMv7 reported `.NONE`.

- Native variadic parameters (`..T`) project to TypeScript rest parameters
  (`...name: T[]`), and `..any` to `...name: unknown[]`.

- `ziran build --target=ts` exports a project to TypeScript through `zi2ts`,
  loading packages from the project's package map as the other build targets
  do; `--export`, `--entry`, `--checks` and `--roundtrip` pass through. A
  module whose file resolves outside its module path, such as through a
  symlink, fails with `module.package_path`, naming both paths. Before, the
  package's names did not match and the export failed to link.

- The ZX engine accepts a negative pointer subscript that stays inside the
  array the pointer points into, such as `q[-1]` with `q := *a[3]`; one
  before the array's first element still traps. Before, any negative
  subscript failed with `problem=pointer`.

## [0.10.2] - 2026-12-01

- Narrow optional native TypeScript and TSX record fields and procedure
  parameters with `=== undefined` and `!== undefined`, or default them with
  `??`. Omission and explicit `undefined` both give an empty native option.
  Partial native records for JSX props go through `nativeInit<T>({...})`.

- Fix a use-after-free when checking a record initializer whose field
  initializers add types to the module. AddressSanitizer caught it on the
  Workshop Passes example.

- `zx2native` x86-64 Linux executables pass Ziran procedures to C functions
  that call back, such as `qsort`'s comparator: a `#c_call` parameter whose
  parameters and result are bools, integers, pointers or floats. Callbacks
  with records, or with pointers under `--checks`, keep the named
  `assembly.gap.machine-c-abi` diagnostic.

- Several threads can run one instance's `--checks` code at the same time on
  ARMv7 and AArch64: pointer slot updates take the same lock as on x86-64.
  Before, concurrent runs corrupted the slot free list and trapped.

- `make go2zi` rebuilds `go2zi` after a Go toolchain upgrade. Before, it kept
  a binary built with the old Go, which failed with "export data version ...
  is greater than maximum supported version".

## [0.10.1] - 2026-12-01

- Native code on ARMv7 and AArch64, Android included, runs a bundle from any
  thread, not only the one that created the instance: each thread has its own
  frame storage, step budget and stack limit, as on x86-64. Before, a call
  from another thread, such as an app's new render thread after resume,
  failed with "the program ran out of value storage".

- `make android-build` links the Android `zi2zx` again. The build targets OS
  `android` (and CPU `arm64` on AArch64), so `std` picks its Android code
  paths; package hashing uses the runtime's SHA-256 and random bytes come from
  `arc4random_buf`, so `zi2zx` needs no libcrypto there.

- Package artifacts built with a locked, clean toolchain keep one identity
  across CI jobs and checkout folders: the key uses the lock's toolchain
  revision and host compiler instead of the built binaries, and leaves the
  toolchain's own `bin` out of `PATH`. Package cache entries reuse objects
  from other entries of the same repository, so a repin transfers only the
  new objects, and published entries stay self-contained.

- The setup action builds a project's pinned compiler once: it moves its build
  into the locked toolchain checkout, so project commands use the tools it
  built, and its build-tree cache saves again (it had required an object
  builds stopped producing in 0.8.0).

- TypeScript can declare checked Ziran laws, theorems, proofs, C callbacks and
  foreign functions through `ziran:contracts`, with typed native checks,
  compile-time evaluation, type information and generic specialization
  predicates.

- Add Workshop Passes in `examples/workshop_passes`: a TypeScript inventory
  service and JSX view that compile through `ts2zi` to one `.zx` bundle and
  print the same HTML ledger on C, Go, native, the ZX engine and WebAssembly.
  `nativePrint` gives TypeScript checked formatted output.

- `c2zi` binds libc callbacks such as `qsort` through named callback slots,
  rejects unstaged callback arguments in any evaluation context with
  `c2zi.call.callback-abi`, and round-trips checked pointer arithmetic within
  one array. Statements before a `switch`'s first label are dead code:
  declarations an arm uses move into the procedure when their initialization
  is provable, and `c2zi.switch.hoisted-storage`, `-type`, `-goto` and
  `-initialization` name the shapes that are not.

## [0.10.0] - 2026-11-30

- Every native integer type (`s8` through `s64`, `u8` through `u64`, `isize`
  and `usize`) is TypeScript `bigint` in checked `.ts` and `.tsx`, so `n`
  literals and integer arithmetic reach native parameters with their exact
  values, and integer constants keep their exact bits. Plain `number` stays
  binary64. Integer literals that do not fit their contextual native type are
  rejected by `ziran check` with `check.integer_literal_range` at the authored
  source, for Ziran and TypeScript alike.

- Round-trip checked Ziran libraries through TypeScript with value records and
  fixed arrays: `zi2ts --roundtrip` exports them as plain typed shapes, and
  `ts2zi` converts them back with the same record identity and deep value
  copies. `check-zi2ts-pair` covers scalar and record fixtures; exports outside
  that subset stop with a named `zir_ts.roundtrip` error.

- Checked JSX keeps native record field defaults inside generic component
  props.

- `c2zi` converts pointer-order comparisons within one array, `void` arms of
  `if` and the conditional operator, and generated `for` ranges through
  `long` and `long long` promotions. The C round-trip matrix covers 74
  programs on Clang 18 and 19, and 16 of the 31 corpus files now import.

- Export checked Ziran to strictly typed TypeScript with `zi2ts`. Node
  programs and libraries preserve fixed-width arithmetic, value copies,
  borrowed views, cleanup and typed host capability calls. The optional
  `check-zi2ts` target checks example and retained native output parity.

- Check `.ts` and `.tsx` with Microsoft's pinned TypeScript Go compiler
  (tsgo) through `ts2zi`, in native builds and the browser playground, which
  loads tsgo as gzip-compressed Go WebAssembly on its first TypeScript build.
  `ts2zi` lowers explicit `tsconfig.json` projects, import aliases and mixed
  Ziran modules to ordinary Ziran source; the Ziran checker applies ownership
  and borrow checks, and diagnostics keep the authored TypeScript location.
  The hand-written TSX frontend is removed. Building `ts2zi` needs Go 1.27;
  the C bootstrap still builds without Go.

- Give nested C locals and inlined bindings unique deterministic names, so
  generated C compiles without Clang shadow warnings while the diagnostic
  stays enabled (Breeze's `workout_moves`, `tai_chi_flat` and `css_parser`:
  374, 322 and 1517 warnings to 0).

- Validate UTF-8 in `std/file` and `std/net_http` through `std/utf8`, and
  remove nine unreferenced compiler declarations.

- Preserve field notes during entry linking, including optional TSX properties.

- Write closures in `.zi` source as procedure literals: `(value: s64) -> s64
  { return value + delta }` is an expression usable as an initializer, return
  value, call argument or record field, on one line or several. Captures are
  inferred from the enclosing locals the body reads, and the target type picks
  the form: a plain procedure type accepts only capture-free literals,
  `Owned(F)` keeps an immutable snapshot and `Scoped(F)` borrows the places for
  the call. Literals lower to the same checked closure IR as native TypeScript
  arrows, so source and saved IR behave alike on every target. File-scope
  initializers, record field defaults and polymorphic procedures reject
  literals for now.

- Compile-time execution evaluates `if value == { case ... }`, including
  `.Member` labels, the `case;` default and `#through`.

- Fix nonterminating borrow analysis for global pointer and view assignments
  by joining origins monotonically; share type-field iteration and cache
  complete borrow-type queries to reduce checking allocation churn. Jungle's
  `--checks` build now finishes at about 20 GB requested and a 770 MB peak.

- Map Linux open flags that differ between x86 and ARM (`O_DIRECTORY`,
  `O_NOFOLLOW`, `O_DIRECT`, `O_LARGEFILE`) to the target's values, selected by
  `CPU == .ARM64` on AArch64 and by `__arm__` for Android ARMv7, so
  directory-only opens reject regular files on ARM.

- Check converter round trips at the IR level: `go_roundtrip` requires both
  Go conversions to save bit-identical checked IR, and `c_roundtrip` runs a
  second `c2zi` pass that must reproduce the Ziran source, checked IR and
  optimized LIR for its fixpoint fixtures. `c2zi` now converts `zi2c`
  locals that are written before they are read, keeps the entry argument
  vector's name, and compares integer conditions with a typed zero.

- Pass typed compile-time values and dependent parameters to record
  generators, and insert checked fields into a record with `#insert`. Folded
  type arguments share one canonical identity, generator and static-field
  types stay distinct from the caller's, and reflection works before the
  record is complete. Checked `.zir` is format 75; regenerate saved `.zir`.

- Evaluate generic procedures at compile time with their inferred type
  bindings, preserving imported type identity. Procedure bodies can `#insert`
  a compile-time string expression to generate statements, expanded after
  generic binding; generic bodies keep pending inserts in saved IR until
  specialization. `type_info(T).is_vec` reports owned vector storage.
  `std/soa` provides `SOA(Row)` records with an owned vector column per field,
  direct indexed access, and `SOAPush`, `SOAPop`, `SOAGet`, `SOASet` and
  `SOALen`, which keep columns in step, deep-copy owned fields on get and
  leave column lengths unchanged on allocation failure. Go output reads a
  fixed array's count with `len()`.

- `c2zi` preserves C enum integer types through typedefs and discarded `void`
  control flow, proves variables, partial arrays and record members are
  initialized before they are read, and lowers backward `goto` regions,
  shared `switch` defaults, fallthrough, labels inside a `switch` and scoped
  `switch` locals. It keeps side effects and their order in `if`, `while`,
  `do` and `for` conditions, accepts safe array parameters, C99 and GNU inline
  linkage, per-function `__func__`, doc comments, and `getchar` and `syslog`,
  and gives precise errors for erased array bounds, variable-length arrays,
  undefined `printf` argument types and unsupported layouts. Exported
  functions survive conversion through an explicit
  `zi2c --retain module:function`; the default `--entry` pruning is unchanged.
  An `if value == { case; ... }` switch with only a default arm no longer
  crashes `zi2c` and `zi2go`, and generated module headers are included with
  `-iquote`, so a generated `stdbool.h` cannot shadow the system header.

- `go2zi` recovers canonical floating-point helpers, exported C ABI bindings
  and callbacks with each binding's C library, owned vector loops and checked
  size expressions.

- TSX interfaces accept optional fields, JSX text children fill scalar string
  props, and enum members can be written with dot shorthand resolved against
  the expected enum type.

- TSX source spans use paths relative to their root, so `.zx` bundles and
  saved `.zir` are byte-identical whatever folder the project is built from.
  `ziran api` on saved checked IR finds authored TSX only through the given
  `--root` and `--module-path`, and stops with an error naming them when the
  source is missing.

- Cut compiler allocation churn: the checker and emitters reuse scratch
  buffers, the linker caches re-export reachability, and the borrow checker
  indexes mutations. Jungle's default build requests about 17 GB instead of
  69 GB, with the same peak memory.

- Align Wasm record constructors with LIR field layout so omitted fields
  stay zero when the compiler reuses stack space.

- Keep the lowered operation source alive while a parse error is reported, so
  diagnostic recovery no longer reads freed memory, and fetch package
  dependencies with a single-commit shallow fetch instead of full clones.
- Supply process argument counts and UTF-8 arguments to native Linux ELF and
  Windows PE executables, including checked argument string lifetimes.
- Elide repeated checked heap-pointer resolution within a block after
  independently verifying allocation size, lifetime and access bounds.
- Publish native JITDUMP code records in the Linux perf format, with an
  executable mmap marker retained for the instance lifetime.

- Add `c2zi` to convert C sources into checked Ziran, and the `c2go` and
  `go2c` pipelines that pair it with `zi2go` and `go2zi`. Fixed-size array
  arguments and results keep their shape across C translation units, including
  early returns. Generated C prints Ziran strings by length, so embedded NUL
  bytes reach the output.

- Add `#note "text"` annotations on record fields and compile-time
  `type_info(Type)` queries, both retained in checked `.zir`.

- Guard polymorphic procedure specializations with a compile-time `#modify`
  predicate. Predicates can inspect bound types and field notes and are retained
  in checked `.zir`.

- Prove view and `Scoped` callable lifetimes (`check.slice_lifetime`,
  `check.capture_lifetime`) only under `--checks` or a module's `#checks`;
  `ziran check` and `ziran ir` accept `--checks` too. Default builds manage
  those lifetimes manually and skip the whole-program analysis: Jungle's web
  build drops from about 18 GB and 20 minutes to 790 MB and 16 seconds.

- Drop moved owned values when generated C or Go cannot grow a vector, and
  report recoverable Go growth failures as `false`. Track every possible
  checked backing field of owned values reached through global pointer aliases.

- Prove sequence summation and reference sorting by induction for arbitrary
  finite sequences, and route guarded bounds order proofs through the proof
  kernel.

- Register the site example builds and native, C, Go and Wasm desktop
  measurements in `bench/bench.zi`, and validate the physical benchmark host in
  Ziran without Harmony environment variables.

- Build partial bootstrap updates from the complete seed tree. The `zstd_go`
  interoperability check uses the installed Go and stops with a message naming
  the fix when it is older than 1.25.

- Run multi-file applications from one `.zx`: assets packaged under
  `ziran/files/` are written once to a cache folder named by the bundle's asset
  identity, and native Linux runs see their executable beside those files.
- Convert pointer arguments and results of checked native x86-64 calls through
  C procedure values at the same foreign boundary as direct calls. AArch64 and
  ARMv7 reject such calls with `assembly.gap.checked-indirect-c-abi`.
- Run ordinary `main(argc, argv)` entries directly in ZX with writable,
  null-terminated arguments. Native Linux executable-path queries identify the
  application bundle, including when it is compiled and run from source.
- Give each emitted deferred-cleanup loop its own identity, preserving named
  break and continue targets when cleanup is copied across multiple exits.
- Link checked program exports to their foreign declarations and retain native
  C library and symbol names. Linux x86-64 bridges variadic and indirect calls,
  callbacks from native threads, naturally aligned records and checked C pointers.
  Pointer-type interning avoids repeated full-table scans for large applications.
  Bridge authored C `free` and `realloc` calls for runtime builder storage,
  preserving heap accounting and checked pointer lifetimes. Checked
  `TextFromCString` measures foreign C strings through libc `strlen`, so later
  reads stay within the measured extent.
  Carry declared native artifacts as verified bundle assets through
  `--native-artifact` and `--native-platform`, with selective archive linking,
  per-target library/symbol mappings and instance-scoped loading. Preserve
  zero-sized record fields in native address calculation.
  Install each native entry's runtime state in a reserved register so packaged
  runtimes load after threads start without consuming static TLS space.
  ZX revision 30, lowered schema 7, machine image 4 and runtime ABI 3 require
  fresh bundles and native cache images.

- Keep native dependency libraries selective when a root module shares their
  basename. SDK extensions can use `--project --current-toolchain` with source
  checking, IR, API queries, builds, bundles and execution to select the
  embedding compiler and standard library while preserving locked dependencies
  and project pins.

- Expire unused compiler parse entries after seven days and trim the parse
  cache toward a configurable 8 GiB disk budget.

- Recognize standard window imports in project-built ZX apps and keep native
  host option layouts aligned.

- Keep borrowed parameter identities stable while checking retained global
  views, preventing compiler use-after-free during large C and Go exports.

- Retain loans for global view cells that receive call or parameter
  results, so clearing the cell releases its backing storage for reuse
  while views left live on any path still reject writes to the backing.

- Run graphical ZX bundles inside ZX Runner using installed platform callback
  libraries after checking their runtime identity and bundle capabilities.
  Preserve literal arguments and application exit status, and close platform
  resources after the application exits.

- Add `go2zi` to reconstruct checked Ziran source from supported Go packages,
  with retained roundtrip checks for the examples and selected Go fixtures.
  Recover typed callback captures, native field and channel-selection
  wrappers, computed slice bounds and mixed-case enums; verify every example
  and the covered native hosts from source and saved IR.
  Reconstruct checked numeric casts, shifts, conditional expressions and
  short-circuit calls without changing branch evaluation order.
  Recover variadic native bindings, including multiple-result SQL wrappers.
  Restore generated map operations and their checked generic record identities,
  and preserve deferred native calls and concrete Go interface arguments.
  Disambiguate same-named records across open imports and retain casts from
  the result context of conditional returns.
  Recover typed `Result(T, E)` specializations and their erased owner module,
  preserving exact Go output for binary decoding and square-root programs.
  Recover named loop exits, continues and while conditions, including captured
  inclusive bounds and collection loops, without changing range steps.
  Recover staged compound assignments with aliasing and recursive RHS calls,
  preserving captured destinations, scalar defaults and integer literal spelling.
  Restore ordered staged arguments, recursive return negation and negative
  literal range bounds without moving calls across earlier variable reads.
  Recover postfix pointer field access and indirect calls, and reconstruct
  validated module startup guards as checked global initializers.
  Start Go modules through import roots so dependency order takes precedence
  over Go filename order, retaining a checked startup graph for reconstruction.
  Recover captured array-view loops, returned aggregate literals and arrays
  inside record fields. Restore typed enum flags, staged callback and record-field
  conditions, contextual float branches and guarded nested range bounds.
  Restore ordered indexed comparisons and mutations, captured string slices,
  typed negative constants, interned scalar tables and signed zero. Recover
  empty array views and short-circuit reads of unaliased locals, and preserve
  explicit discards separately from generated unused-variable guards.
  Recover exporter-owned host_api bridges as checked foreign declarations,
  preserving opaque byte pointers, floating argument conversions, reserved field
  spellings and host writes through bounded recursive views.
  Recover checked Vec specializations, scalar growth, indexed reads and bounded
  views while preserving conditional mutations and complete implicit cleanup guards.
  Recover recursive vector ownership through records and fixed arrays, swaps,
  clear/free, checked Get/Pop options, fallible cloning and owned text builders.
  Preserve allocation recovery and exact Go staging through those roundtrips.
  Recover canonical TextView patterns for borrowed bytes and owned Text while
  retaining byte lengths, ownership and capture/evaluation order, including
  UTF-8 validation, binary decoding, path cleaning and owned formatting.
  Preserve file-private procedures and globals through Go conversion, including
  C internal linkage and header visibility. Copy authored Go array range operands
  once, retain native array lengths/capacities and counted slice/string lengths,
  and diagnose builtin printing's unsupported Go runtime formatting explicitly.
  Recover generated typed-pointer casts and staged constant pointer indexing,
  including native argument vectors. Lower authored empty, sparse and keyed
  array literals with zero-filled omissions and source-ordered value evaluation.
  Recover checked vector pushes through stable local and parameter pointers,
  preserving value evaluation order through Base64 decoding and encoding.
  Recover checked VecReserve, VecResize and bounded resize allocations, pushes
  through indexed vector receivers with effect-free values, and native `New`
  allocations of scalars and module-local plain records.
  Recover vector growth, appends, swaps, clears and frees through stable
  pointer receivers and their fields, `BuilderAppend` of `TextView` bytes,
  partial record literals with owned fields, and staged captures read through
  builtin lengths, call statements and local addresses.

- Order generated C record definitions through fixed-array element dependencies.
  Emit fixed arrays of slices as arrays of native slice records in fields, local
  storage and globals.

- Export checked native object/function pointer conversions through typed,
  equal-width representation copies in C, preserving dynamic symbol loading
  and callback data without nonstandard C99 pointer casts.

- Keep Go-backed ZIP and zlib stream buffers pinned until compression or
  extraction finishes, including PNG encoding for desktop tray icons.

- Allow source-relative imports across Ziran, native TypeScript and TSX files.

- Convert negative integer constants to unsigned Go types through their
  two's-complement bits, covering SIMD shift counts and explicit casts, so Go
  exports accept the same programs as C.

- Preserve typed field borrows and nil pointer arguments at the Go C boundary,
  including native output handles, while retaining cgo pointer checks. Invoke
  Go-defined callbacks directly in Go while preserving their C ABI identity.
  Run the portable thread API with native goroutines and Go synchronization,
  including mutex-backed condition waits and wakeups.
  Construct audio output views with native slices on both C and Go.

- Keep authored C-symbol and host imports inside Go when their checked program exports
  match. Support process arguments and native pointer/callback unions, remove
  the Go function-table limit, and retain constants used by linked laws.
  Lower flat by-value C record arguments through field adapters and permit
  typed C variadic calls with native argument promotions. Size foreign binding
  storage from the checked module instead of silently dropping imports, and
  adapt standard C calls through their actual header declarations. Keep cgo
  entry names separate for compatible pointer bindings in different modules.
  Preserve enum casts, native procedure identity, pointer integer conversions
  and constant global initializers. Disambiguate Go function names and avoid
  Go's implicit platform filtering of Ziran module filenames.
- Add native Go process startup, polling, waiting and cancellation through
  Ziran's Go bindings, with one reaping goroutine per child.
- Match C vector growth in Go while keeping generated temporary names separate
  from authored variables, and preserve bounded reserve and clone behavior.

- Support scalar and pointer `#c_call` callbacks on Go through native cgo
  trampolines, preserving function addresses across imports and global
  initializers. Cover native worker threads and checked IR, and forward
  repeatable `--define` options through zi2go. Bootstrap updates validate
  candidate seeds before publishing, allowing compiler-module changes to
  pass their seed comparison without replacing unverified seeds.

- Keep C output and header includes relative to the output directory when a
  directly loaded source retains an absolute file identity.

- Set up the compiler from the repository URL and exact revision in the
  project's lockfile, including Gitea-hosted revisions absent from GitHub.
  Keep Gitea publication in its owning workflow instead of referencing absent
  native-runner steps in the GitHub check workflow.

- Omit unused native C range indices when a nested loop shadows the index,
  while retaining reads of the outer index before and after the nested scope.

- Allow request-local native HTTP TLS context configuration and CA files. Keep custom TLS connections private so borrowed callback state and trust settings cannot leak into pooled requests.

- Preserve imported record identities when borrowing or indexing vectors through
  another module, including native TSX slices of aliased record types.
- Keep editor positional-read offsets 64-bit on native and WebAssembly targets,
  and select the matching `pread64` ABI on Android.

- Release the owned intermediate buffer after capped file appends while preserving whole-file ownership and rollback behavior. Verify repeated successful reads and refused oversized reads under address, undefined-behavior and leak sanitizers.

- Expose borrowed response-header observers and encoded-body control for bounded native HTTP transfers. Preserve decoded transfer defaults, direct proxy/redirect behavior and pooled-handle reuse; include the retained native HTTP fixture in the regular checks.

- Keep capturing callbacks with slice parameters canonical through checked IR
  serialization and rechecking. Preserve generic type visibility when adding a
  type application grows and relocates the module type array.

- Preserve a native text view's checked argument position, name and source
  location when removing an identity conversion inside a call.
- Fingerprint populated Git submodule directories by their actual working
  contents when child Git metadata is absent, and include initialized child
  working edits in native artifact invalidation.

- Add optional 64-bit Linux `std/decimal_linux` arithmetic using mpdecimal 4,
  with arena-owned coefficients, exact binary64 construction, explicit contexts,
  rounding/status/trap results and owned formatting output. Programs without
  this import keep no mpdecimal dependency.

- Add full default Unicode 17 uppercase mappings to `std/unicode.Upper`,
  including multi-scalar expansions, with source/saved-IR C, Go and portable
  conformance coverage generated from the official Unicode tables.

- Validate generated callback environments after signature normalization and in
  their declaration's module context. Preserve checked scoped borrows when
  linking or loading IR, including callbacks that update caller-owned views.

- Include native C module headers by their checked output filename, keeping
  private file-import identities independent of authored source filenames.

- Keep native pointer-range loans on their pointee rather than the record or
  array storing a raw pointer. Preserve checked address aliases and returned
  backing paths without borrowing mutable caches of foreign buffer addresses.
  Retain views written through checked aliases in their actual owner, and keep
  unrelated native handles out of global-view cleanup proofs. Copy record-field
  view origins independently of the alias's address loan.

- Keep project source entry identities separate from declared package modules.
  Preserve authored entry spellings and checked IR filenames, disambiguate actual
  output collisions, and retain relative saved imports independently of identity.
  Preserve internal open-import aliases when saving those locations so checking
  saved modules does not create duplicate aliases.

- Share native assets, clock, process and file services between portable-program
  hosts through `std/guest_host`, with reply storage owned by each instance.
  Expose typed process identity, accounting units, signals and shell execution
  through `std/guest_process`. Reject embedded NUL in shell commands and reclaim
  temporary file-read storage after copying host replies.
  Reuse the native civil-clock provider for wall milliseconds, including its
  checked platform-specific timestamp layout instead of a duplicate fixed-width ABI.
  Bind the exact standard guest module identities emitted by standalone and
  checked project builds through the same native capability dispatch.

- Save entry-selected checked IR without native-only folding or record-field
  pruning. Preserve canonical expression graphs and host providers so direct
  source and saved-IR portable bundles agree.

- Preserve the exact backing field of returned native views. End a global view's
  loan only when every relevant path clears that owner before mutating its
  storage, including named nested fields. Retain independent aliases and local
  views through calls and joins; share read-only intrinsic effects with the
  ordinary mutation checker. Recursive cleanup that cannot write the backing
  preserves safety without establishing a clear.
  Track retaining fields through nested calls and typed owner-clearing helpers,
  including forward declarations, while keeping opaque callbacks, pointer
  rebinding and interior pointers conservative.

- Preserve named string and real constants in compound global initializers
  through generated C/Go, portable and direct native output.

- Combine the positive text-mutation fixtures and remove thirteen redundant
  check or execution commands from the text-mutation and portable-global checks.
  Keep source/saved-IR byte comparisons and unique backend and instance-lifecycle
  assertions in the existing checks.

- Check explicitly bounded native pointer slices and preserve their caller's
  backing storage through pointer-returning helpers. Reject expired views and
  writes through string aliases. Preserve zero-copy Go text views and real
  portable/Go literal terminators without changing the visible string length.

- Preserve native C linkage for package-private implementations used by another
  module in the same package. Keep their types, constants and generated default
  helpers available internally while rejecting external source access. Keep
  generic specialization linkage consistent with strict checked-IR metadata.

- Allow checked Scoped callbacks to update borrowed models and read captured
  views for the invocation. Preserve immutable owned captures and reject escaping
  views. Inline array and record copies retain their own backing storage. Track
  mutually exclusive branches without dropping loans at their join.

- Support native pointers to fixed arrays in locals, records, parameters,
  returns, callable slots and collections across C, Go and portable output.

- Fingerprint artifact dependencies from their working bytes without creating
  a Git index or changing the shared index. Preserve content identity when a
  concurrent commit records unchanged bytes; report unreadable input explicitly.

- Add checked native record initialization with `nativeInit<T>` and explicit
  borrowed slice types with `NativeSlice<T>`. Lower TSX `BuilderPrint` through
  the shared native formatting rules, preserving explicit integer widths and
  authored diagnostics through source and saved-IR execution.

- Add `#scope_package` for native implementation boundaries. Preserve the
  package owner and declaration visibility in checked IR format 71, and
  project editor declarations for the requesting package without exposing
  another package's private names. Rebuild saved IR with the current compiler.

- Generate TypeScript editor declarations from the real checked native module
  graph with `ziran api --typescript --out build/.ziran/types --project`.
  Preserve resolved import spellings, generic records, native scalar boundaries,
  enum values and callable signatures; publish the resolution manifest last and
  invalidate it after a failed check. Unsupported native projections report an
  error. Whole-application editor coverage remains in progress.

- Use TypeScript syntax for checked native references (`NativeRef<T>`,
  `nativeRef`, `nativeDeref`), borrowed ranges (`nativeSlice`) and caller-location
  defaults (`nativeCallerLocation()`). Reject the former Ziran spellings in
  TS/TSX sources. Add native integer bitwise operators with standard precedence,
  explicit wide-index/UTF-8 reads (`nativeAt`) and storage writes (`nativeSet`).

- Initialize native model/TSX view import cycles once when the intervening
  modules have no runtime initializers. Share startup dependencies across C,
  Go and portable lowering; retain errors for actual initializer cycles.

- Avoid an extra register copy for x86-64 immediate integer multiplication
  when its input remains live. Keep the existing power-of-two and factor-31
  specializations; matched Alpha trials improve indexed record updates by
  about 2%, with the wider standard workload mean unchanged.

- Declare cyclic native/TSX interface types before C header includes, and keep
  inline bodies behind the same complete-type rules as their signatures.
  Preserve contextual scoped callbacks and captured slice indexing in C and Go.

- Resolve imported native foreign procedures through ordinary typed module
  exports. Preserve host capability identity, checked signatures and bindings
  across TSX aliases and saved IR, including unbound native host linker symbols;
  rebuild checked IR with format 70.

- Share C compiler annotations in `ziran_compiler.h` instead of repeating
  portability macros throughout generated sources and inline headers.

- Resolve imported global record and callable types in their declaration module,
  including pointer, array and generic storage. Keep TSX loop identities and
  continue steps local to each function and nested callback.

- Add checked defaults to named TypeScript functions and preserve authored
  caller columns through native and saved IR, including JSX component calls.

- Check borrowed callbacks and views through deeply nested and recursive record
  declarations without a depth cutoff. Keep bound native provider names when
  saved modules are emitted as separate C programs, including a TSX `main`
  provider alongside the process entry.

- Add checked stack-borrowed `Scoped<Signature>` native callbacks and defer JSX
  children according to their declared props type. Keep aggregate child values,
  nested container ordering and authored source locations through saved IR.
  TS interfaces require all declared fields; native references use the checked
  `nativeRef` and `nativeDeref` intrinsics.

- Keep owned callable ABIs tied to their checked signature declarations across
  import aliases and linked builds. Preserve nominal generic arguments and
  lexical helper dependencies in saved and entry-linked IR. Native TSX module
  `let` bindings use typed storage and initialize once in source order.
  Portable component state exports include public slots only; private runtime
  storage stays local to its instance.

- Preserve decimal exponents across native floating-point formatting trials,
  and keep full normal and subnormal float output in portable and hosted runs.

- Preserve generic procedures' defining-module helper calls through package
  re-exports. Checked IR supports explicit `--retain module:function` native
  host roots through the same root selection as portable bundles.

- Capture native TSX actions in move-only `Owned<Signature>` callables with
  immutable owned snapshots, checked borrow lifetimes and deterministic cleanup
  through source and saved IR on native and portable targets.

- Select packages by exact lock identity through `pkg path` and `pkg paths`,
  including transitive dependencies with the same manifest name.

- Serialize package-triggered builds of a pinned compiler. Concurrent project
  commands wait for the same complete build instead of racing generated files
  or starting a launcher while its companion tools are still being built.

- Native script runs select dependency libraries from the modules they include,
  matching native builds. Unused optional codecs no longer become link
  requirements, and script caches track the dependency link metadata.

- Preserve architecture-specific assembly in ZX revision 29 through source and
  saved-IR builds. Native ZX selects compatible templates by architecture,
  OS, ABI and usable CPU features, with the portable body as the default.
  Explicit target-only procedures verify their requirements before initialization.

- Accept `.ts` and `.tsx` sources directly in the compiler and package tools
  for the supported native TypeScript subset, replacing the `tsx2zi` prototype.
  Native generic record types share Ziran's checked specializations. Collection
  `for...of` evaluates its source once, borrows named storage and releases a
  fresh owned collection on exit through the ordinary checked IR.
  Generic applications preserve declaring module and private file identity,
  including nominal arguments, while aliases of one declaration agree.

- Generate a checked C process entry with `--emit-main --entry module:function`
  without invoking a C compiler, for native hosts and browser build systems
  consuming ordinary source or saved IR.

- Keep small loaded records in scalar registers through member updates,
  stores and block transfers on native targets, avoiding temporary record
  copies while preserving snapshots across writes and calls. Checked memory
  accesses retain their aggregate validation. Indexed array reads and writes
  into parent aggregates use the same scalar path.

- Install the `zi2c` launcher on PATH so native compiler tooling can find it.

- Expire native script builds after 24 hours without use, cleaning up after
  scripts finish at most once per hour while preserving active builds.

- Bind generated C foreign declarations directly to their linker symbols,
  using readable module names; remove forwarding wrappers and per-binding guards.
  Keep package namespaces readable, including names such as `kryon__system_theme_linux`.

- Prune branches guarded by unregistered callbacks and unwritten boolean globals
  in closed native entry links, then discard empty hooks and constant-result
  calls when their arguments have no effects. Keep separate generated module
  files and preserve live registration and escaped addresses.
  Finalize record layouts and validate the surviving graph once pruning stabilizes,
  instead of repeating whole-program checking after each shrinking pass.

- Name generated callbacks after their owning procedure and specializations
  after the original procedure and concrete type. Qualify colliding record
  names with their module; retain identity suffixes where required.

- Marshal Windows x86-64 host record arguments and return values using the
  Win64 C ABI, including padding, floats, nested arrays, hidden return
  pointers and scalar arguments that spill to the stack. Direct native GUI
  executables can now call full frame-input and text host services.

- Match host record types from dependency aliases and readable package identities, preserving exact module and field checks.

- Name dependency modules and generated symbols after their import aliases instead of repository addresses and revision hashes. Conflicting pins under one name require an explicit dependency alias.

## [0.9.0] - 2026-11-25

- `zx2native` on Linux x86-64 now implements the full System V AMD64 C ABI for registered host-library veneers: arbitrary records (including mixed float/integer/padded structs such as `Rectangle`, `Color`, `Vector2`, `BundleInput`, `TextRequest`), stack-spilled arguments past six integer / eight SSE registers, and record return values (both <=16-byte register returns and >16-byte `sret` hidden-pointer returns) marshal between Ziran's packed record layout and C's naturally aligned struct layout. This lets native executables produced from portable `.zx` bundles link full platform UI/SDL/GPU host libraries directly instead of hitting `assembly.gap.machine-host-abi`. `tests/machine_elf.sh` covers `Color`/`Rectangle`/stack-spilled calls, `string` returns, and 14-field padded struct returns.
- Setting `ZIRAN_JIT_DUMP` to an absolute directory makes the in-process native loader publish each instance's loaded code as a JITDUMP file there (`jit-<pid>-<sequence>.dump`) before it runs: one JIT_CODE_LOAD record per program function, with its loaded extent, so perf's JIT interface attributes samples to function names. A run without the variable writes no file. `tests/native_load.sh` checks the header, the records and the named function.
- A host library registered for `zx2native` may be an `ar(1)` archive of ELF64 x86-64 relocatable objects instead of a shared object. The Linux executable links the members its capabilities reach, each once, with their text, read-only data, writable data, zero fill, GOT entries and relocations, and the capability's veneer calls its member directly, so the executable stays static and has no interpreter or dynamic record. An unsupported section, relocation or symbol is the stable `assembly.gap.machine-archive` diagnostic naming the capability, member and symbol, and the old output is kept. `tests/machine_elf.sh` links and runs an archive, rejects an undefined member symbol, and keeps the shared-library case green.
- `zx2native --platform linux|windows` supplies the ZX Runner's file and clock services itself, so a program that uses `std/guest_files` or `std/guest_clock` links into the same static ELF or PE32+ as any other instead of stopping at a host-capability gap. The linker names the nine `host_api` services by function and signature, keeps them apart from library imports so the ELF stays static and the PE imports only what a veneer calls, and emits each veneer after the library ones. Linux veneers make the system calls with the path in a 4 KiB stack slot; Windows veneers widen UTF-8 paths to UTF-16 with `MultiByteToWideChar`, convert listed names back with `WideCharToMultiByte`, and import `GetFileAttributesExW`, `CreateFileW`, `ReadFile`, `WriteFile`, `DeleteFileW`, `MoveFileExW`, `CreateDirectoryW`, `FindFirstFileW`, `FindNextFileW`, `FindClose`, `QueryPerformanceCounter`, `QueryPerformanceFrequency` and `GetSystemTimeAsFileTime` as needed. A read or a listing grows a heap block through the runtime's resize entry and shrinks it to the final length; the block stays allocated. `tests/machine_elf.sh` and `tests/zx_windows_parity_cases.zi` run one program that writes, reads, renames and removes a file (with a non-ASCII name), lists a directory and reads both clocks on Linux and under Wine.
- `zx2native --platform windows` writes each line of standard output to a console once it ends, as the Linux ELF does, while a redirected or piped descriptor keeps whole buffers: the buffered runtime asks `GetConsoleMode` once, so an image with more than one console call imports it beside `GetStdHandle`, `WriteFile` and `ExitProcess`; hello, with one call, still imports the three. `tests/zx_windows_parity_cases.zi` runs a program that prints, works and prints again under a pseudo-terminal on both systems and times its first line.
- `zx2native --platform windows` writes x64 unwind data for every function with a prologue: a `.pdata` `RUNTIME_FUNCTION` and a `.xdata` `UNWIND_INFO` record that walks the pushed frame pointer and the stack allocation. The record starts where the frame does, after an early return that leaves before any frame exists, so a Windows stack walker attributes frames from the first byte.
- `zx2native --target armv7 --platform linux|android` writes a static ARMv7 ELF32 (EM_ARM, EABI5) with its own runtime, matching the AArch64 writer: the entry stub sets the stack limit, calls the initializers and the entry, and ends through the runtime's exit; the console writer is A32 machine code emitted from Ziran source. Both ARM rows run on their devices (Pixel 4a and Moto e6 play) and both report a named gap for a facility they do not carry.
- `zx2native --target aarch64 --platform linux|android` writes a static AArch64 ELF with its own runtime: the entry stub sets the stack limit, calls the initializers and the entry, and ends through the runtime's exit; the console writer is AArch64 machine code emitted from Ziran source. The image resolves every relocation at link time, so it needs no loader. A program that calls a formatter or a host capability is still a named gap.
## [0.8.0] - 2026-11-23

- Build native AArch64 and ARMv7 images with indexed relocation lookup, so each image relocation visits only its own instruction's machine relocations instead of scanning the whole program. Both devices pass the 81-program parity.

- ZX Runner: `make install-user` installs the `zx` command, the `.zx` file type (`application/x-ziran-bundle`, recognized by name and by its `ZX\0\0` header) and a desktop entry that file managers use to open `.zx` files. `zx app.zx` runs any bundle with the toolchain's runtime and hands it to no other program. It first explains a file that is not a ZX program or uses an older or newer ZX format, and names a bundle that needs platform capabilities, such as a window, that the runner does not provide. Started without a terminal, it also shows failures in a dialog.

- Removed `std/rss_scan` (feed item and tag scanning: `FeedNextItem`, `FeedTag`, `FeedCopyText`). The standard library has no replacement; a program that needs it copies `std/rss_scan.zi` from commit c3ef9fb2, the last one that has it, into its own module root.

- Removed `std/http_get_linux` (`GetHttps`, `GetHttpsCapped`). Use `std/net_http`: `SendCapped` with an `HttpRequest` whose `method` is `"GET"`. Commit 4c62f8b8 is the last one that has the old module.

- `#caller_location` names the call site's file relative to its module root, or by its package and the path inside that package, so the same sources build the same output from any folder or package cache.

- ZX embedders can request an active guest stop from another thread, including during initialization and library calls.

- Hosted ZX applications can open from a read callback with a smaller instruction store when running on the portable engine.

- Compile hot packed ZX integer instruction runs on Linux i386 with bounded executable storage and the interpreter's work, fuel and failure locations.

- Speed up large record and array loads in the ZX instruction engine.

- Check public API declarations and examples for a selected backend and platform with `ziran api`.

- Pack checked ZX libraries for explicit OS and CPU targets with `ziran pkg zx pack-ir --locked`.

- Reduce portable ZX integer execution overhead by reusing canonical operands and looking up edge metadata only at branches and jumps.

- Allow instruction-engine hosts to borrow packed read-only scalar slices for synchronous callbacks.

- Add optional bounded progress and cancellation callbacks to PNG/JPEG decoding while preserving the ordinary image readers.

- Add compact/reference instruction-budget parity coverage and retained i386 runtime comparisons; the unproven interpreter optimization candidate was withdrawn before installation.

- The portable ZX engine reuses frame storage for large record and array snapshots with disjoint lifetimes.

- Package locks preserve each dependency's own name and exports when multiple refs select the same local override.

- ZX supports indexing typed pointers. The engine and checked native backends use the backing allocation to reject invalid indices.

- The portable ZX engine can resize a heap block using adjacent free space on both sides, avoiding a replacement allocation when the combined space fits.

- The portable ZX engine reuses storage for temporary derived addresses across branches, so loops can traverse large buffers without filling the address table.

- Native ZX can run with a smaller temporary frame arena when the host cannot reserve 256 MiB of contiguous address space.

- Speed up SHA-256 verification on hosts without SHA instructions.

- Package tested native Ziran toolchains in Gitea by exact source revision and Linux host profile.

- Distribute checked packages as versioned `.zx` libraries for source-free imports in ZX and native builds.

- Publish and fetch verified `.zx` images and checked compiler companions through Gitea. Package locks can discover and pin compatible checked dependencies for source-free ZX builds.

- The engine-only ZX reader can decode directly into compact instruction storage and expand one function at a time for verification and planning.

- Compact ZX execution uses half the storage for value locations when the configured limits fit a signed 32-bit encoding. Larger plans retain 64-bit locations.

- C embedders can use `BundleOpenEngineReadAt` to reduce the engine’s verified instruction storage. A host allocator can release the unused storage through an optional shrink callback.

- C embedders can open seekable ZX app images through `BundleOpenReadAt` without keeping a full input buffer. The callback is needed only during verification, and images with assets, module linkage, or additional attachments use the byte-based API.

- Native x86-64 code copies and clears fixed-size values through 512 bytes with inline vector instructions, takes register hints from actual control-flow predecessors, creates a stackless leaf's frame only when a fuel check traps, and copies only the used members of record snapshots read through constant fields.

- `zx` hosts bundles in-process and gives them files, the clock, arguments and environment, and their own embedded assets (std/guest_files, guest_clock, guest_process, guest_assets); a capability it lacks is named in the error.

- `ziran api --json` exposes optional type-checked, runnable usage examples for public symbols.

- Native instances release temporary frame reservations while idle, so multiple bundles fit in a 32-bit address space without reducing the active frame limit or checked pointer protection.

- Embedders can route instruction-engine ZX output through a per-instance console callback, including output from global initializers.

- In-process native ZX resizes large heap blocks through the allocator instead of always allocating and copying a replacement. Growth remains zero-filled and checked aliases are invalidated even when the address stays the same. The Vectors kernel on Alpha took 38.19 µs instead of 40.04 µs in 11 matched rounds, against 34.07 µs for C.

- Wasm stores can copy a loaded record directly from its source when no intervening effect requires a snapshot. Copies through pointers preserve partially overlapping memory in either direction.

- The shared optimizer resolves calls through known function addresses, gives calls inside loops a larger inlining budget, and restores borrowed input on resource-limited specialization. Standalone ZX tools now rebuild when the specialization module changes.

- Source and saved module graphs can grow beyond 1,024 files, with bounds checked against available addressable storage.

- Platform conditions in modules with file-scope enum imports no longer force an otherwise ordinary import cycle to resolve at compile time.

- Executable ZX identities hash whole byte ranges through the runtime’s shared SHA-256 implementation, including CPU acceleration where supported, instead of feeding a separate hasher one byte at a time. Identity validation and resource limits are unchanged.

- The native disk cache reloads ARMv7 and AArch64 machine images, including the ARMv7 runtime helper relocations. Android apps reuse compiled code across launches.

- ZX lowering turns a range test with literal bounds, such as `code >= 12288 && code <= 12543`, on a stable local, record member or fixed-array element into one unsigned comparison. Kryon's TextIdeographic drops from 55 to 41 instructions, and the Text widget scenario ran faster in Wasm in 8 of 10 alternating Alpha rounds, with the paint result checked on every call.

- Wasm frames hold only the record slots a procedure still uses. A large record read in place, or a zeroed record that is never built, reserves no frame space, so Shovey, whose level replay reads single fields of a 306 KB global, compiles to Wasm instead of exceeding the 8 MB frame limit.

- On x86-64 and aarch64, native console prints read their arguments straight from the saved registers instead of decoding each by type. On Alpha, arrays.zi went from 1.018 to 0.490 µs per call, enums.zi from 0.353 to 0.177, below Wasm, and loops.zi from 1.560 to 0.720.

- Native ZX gathers standard output in the same console buffer as the engine and hands it to stdio once per run, and before standard error, a host capability call or a trap report. On Alpha, arrays.zi went from 1.150 to 1.023 µs per call, enums.zi from 0.392 to 0.360 and loops.zi from 1.780 to 1.600.

- Native host calls resolve each function's capability or platform service once per instance, keep up to eight arguments on the stack instead of allocating them, and format printed integers directly. On Alpha, arrays.zi went from 2.075 to 1.122 µs per call, enums.zi from 0.686 to 0.378 and loops.zi from 3.155 to 1.718.

- `BundleInstanceOptions.unbounded` runs an instance without step metering: native code for it is built without fuel checks, like an unbounded executable, and takes no step limit. The standard and example benchmark hosts use it, as C and Wasm run unmetered. A normal native run now leaves its output to stdio buffering, as the engine does, instead of flushing stdout and stderr on every call. On Alpha, enums.zi went from 1.213 to 0.688 µs per call, arrays.zi from 2.563 to 2.059, score.zi from 0.033 to 0.022, dijkstra by 24% and fannkuch-redux by 14%.

- In-process native ZX no longer makes a system call on every entry: each thread keeps its stack range, and a forked child looks it up again under its own limit. Records & calls (score.zi) went from 0.511 to 0.032 µs per call on Alpha and text_demo.zi from 0.512 to 0.033 µs; arrays, enums and loops took 13–30% less time.

- Fixes: native ARMv7 and AArch64 code reads and changes members of large records and globals in place, as x86-64 code does, instead of copying the whole record into the frame for every access. Shovey's `LevelReplayPump`, whose 12 MB frame stopped it at its frame limit when Play was pressed on an ARMv7 phone, now needs 1.8 MB on every target. A record or array built from zeros is zeroed in one pass instead of one store per member, so Shovey's native code shrinks from 6.4 to 1.4 MB on ARMv7 and from 2.8 to 0.9 MB on x86-64, and its AArch64 build, where one 4.7 MB function put branches out of range, now compiles.

- Native code is verified once: the encoder no longer verifies again a program register allocation just verified, which shortens a phone's on-device compile. The native disk cache now works in Android apps: a library linked without a GNU build ID, as reproducible APKs are, is identified by its code, and an app process caches in its own cache directory, so only the first launch after an install compiles a bundle.

- Fixes: generated C declares a generic procedure's copy for its caller when the copy's signature names a type through the template's own import alias and the caller has a module-scoped import of that name; GCC 14 rejected the call as an implicit declaration (Kryon's text Draw called from Terminal).

- ZX applications can load separately compiled libraries with verified typed imports, independent instances, export inspection and state-preserving replacement. The loader checks dependency graphs and accepts explicit module roots.

- Most of the compiler builds from Ziran source, bootstrapped from generated C seeds: source parsing, module discovery, declaration parsing, compile-time evaluation and condition selection, IR cleanup, the frontend IR, compiler contexts, source documents, diagnostics, paths, semantic IDs, SHA-256 and law checks, the checker (expressions, statements, values, functions, whole programs, generic linking, SIMD rules, borrow analysis), the C and Go backends with their SIMD and x86-64 assembly emitters, the checked IR codec, module loading, locked package resolution, executable ZX asset collection, entry linking for the C, Go and native backends, inline assembly checking and its C emission, and the ZX embedding API (`include/ziran_host.h`). The saved IR format and the C interfaces are unchanged.

- `ziran run app.zx` hands a bundle only to a runtime provider built by the same toolchain: a `.host` registration records `ziran version --identity` on its second line, and a provider of another build is refused with both identities.

- `ziran lock` and `ziran update` refresh checked-library entries saved under another toolchain instead of refusing; builds name the package and `ziran lock`.

- Generated C names a `#program_export` that two linked package revisions define, gives one type application one C type in every module that spells it, and keeps constants, globals and types off the runtime's and libc's names.

- Nested array literals work at file scope and in procedures: `table: [2][2]s64 = .[.[1, 2], .[3, 4]]`.

- Inside a project, `ziran api PACKAGE/MODULE` prints that package module; options may follow the input files, a module name that selects nothing is an error, and text output lists record fields and enum members.

- A syntax or import error says under it that checking stopped there, and a rejected `--bind` says which side is missing or which module already binds the capability.

- Go's `uintptr` is declared with `#type #foreign builtin "uintptr"`.

- New standard modules for Limbo ports: `std/list`, `std/pool`, `std/tuple`, `std/rune_text`, `std/zx_conc` and `std/bundle_guest`. `std/grapheme` answers ASCII text without its tables.

- Two dependencies that name one repository by different URLs share one module namespace under a local override.

## [0.7.0] - 2026-11-18

- Wasm now runs all three Kryon widget scenarios faster than Go, and two of them faster than C: Button takes 2.46 µs, Text 3.59 µs and Input 3.24 µs per two frames on Alpha, against 4.33, 3.89 and 6.59 µs in Go. Wasm code reads a record's fields where the record lies instead of copying it, builds records where their caller or parent keeps them, writes a single changed field in place, and writes zeroed records with wide stores or `memory.fill`. `zx2wasm --unbounded` makes a module with no step budget for runs that need none.
- The optimizer inlines small procedures, reads record members through the inserts that built them, drops unused calls to procedures without side effects, specializes calls that pass a literal Boolean controlling a loop, and turns recursion such as `Fib(n-1) + Fib(n-2)` into an accumulator loop. It hoists fixed member reads, such as a slice's data and count, out of loops and rotates loops whose test loads from memory, so JSON round trips run 9.7% and radix sort 6.8% faster. It also folds interval checks such as `value > 1000 || value < 0` into one unsigned comparison. A Kryon widget's theme lookups become the constants they read.
- Native x86-64 code is faster. Division and remainder by constants use multiplies and shifts, constant shifts use immediates, and floating-point values stay in XMM registers across calls that leave those registers alone. Small blocks are allocated in process, so binary-trees runs in under half the time of the C reference. Functions and loops are aligned, so an unrelated edit no longer moves a loop's speed, and `--checks` builds no longer branch around their traps. Float64 `sqrt` and `std/math.Sqrt` use the hardware square root on x86-64, AArch64 and ARMv7.
- New standard library features: `std/base64` encodes and decodes RFC 4648 base64; `std/jpeg` reads baseline and progressive JPEGs and writes JFIF on every target; `std/png_linux` inflates PNG data portably; `std/finite` has inline `Finite32` and `Finite64`; and `std/parallel` adds `ParallelProcessors` and `ParallelInitLanes`.
- Audio is part of the core standard library, independent of Kryon: mixing, PCM streams, WAV with IMA and Microsoft ADPCM, MP3, and Ogg/Vorbis with streaming and seeking, played through SDL, WebAudio, or AAudio and OpenSL ES on Android.
- Fixes: integers format correctly across the full signed 64-bit range, including the minimum value. The native runtime builds on ARMv7 again. An in-process native run of an entry without a result reports zero. Register allocation no longer copies a register from an unrelated block across a block edge.
- The Targets page on the website compares C, Go, native ZX and Wasm in microseconds, all measured on one physical host at one compiler revision. It covers a 29-workload standard suite with independent C and Go references, Kryon widgets and JSON/UTF-8 workloads, with raw samples and generated code to download.
- Known issue: on ARMv7, native ZX can stop Kryon's `LevelReplayPump` at its frame limit. The fix is not in this release.

## [0.6.0] - 2026-11-16

- Ziran is manually safe like C by default: native x86-64, AArch64 and ARMv7 code, Wasm, generated C and the checks Ziran writes into Go carry no defensive runtime checks, so pointers are addresses and indexes are raw. Build with `--checks` to get every bounds check, pointer token and trap as before, or write `#checks` at the top of a module, before a block or statement, or before one index or slice access to check exactly there. The ZX header records how a bundle was built. The portable engine stays checked.
- Native code is much faster: tail calls, functions without frames, small records held in registers one field per register, copy-free reads of large-record fields, `[base + index*scale]` addressing, hot blocks laid out to fall into each other, and register allocation that gives a loop-carried value and its copy one register. Kryon's widget scenarios run natively in 8.6 µs (Button), 9.6 µs (Text) and 13.1 µs (Input) per two frames on Alpha, 121–185× faster than 0.5.0 and within about 3× of C.
- A native ELF carries only what the program uses: fuel, traps, stack checks, the pointer runtime, the heap and console buffering appear only when referenced, and `examples/hello.zi` is a 254-byte executable whose `main` is a few instructions.
- `zx2native --target x86_64 --platform windows` writes a Windows x86-64 PE32+ console `.exe` from verified ZX, with no C runtime and only the kernel32 imports the program uses.
- On linux-armv7, Android included, `ziran run app.zx`, `zi2zx run` and the embedding API run bundles as native code by default; ARMv7 code keeps 64-bit values in register pairs, and all 72 parity programs print the engine's output on an armeabi-v7a phone.
- `zx2native` writes Linux x86-64 executables for programs that call host capabilities, linking each capability by name from a registered host library (`NAME.library` beside the `.host` players in `ZIRAN_HOST_PATH` or `~/.local/share/ziran/hosts`).
- Native compilation is faster on very large programs: the 28.7 MB Unicode conformance bundle compiles in 7.4 s instead of 81 s.
- The plain `ReadU16LE`, `ReadU32LE`, `ReadS32LE` and `ReadF32LE` read at any alignment, as C does.
- The website's target and widget tables show fresh native measurements from Alpha, with the generated C, Go, ZX, checked IR and raw samples to download.

## [0.5.0] - 2026-11-16

- ZX runs as native code by default on Linux x86-64 and AArch64, Android included: `ziran run app.zx`, `zi2zx run`, the embedding API and Kryon's players run a bundle's verified program as native code in W^X memory. Stray and freed pointers, double free, out-of-range indices, read-only stores and runaway recursion trap; a native gap is a named error and nothing falls back to the engine. `--backend engine` picks the portable instruction engine.
- Native code is fast: on Alpha's Intel Core i7-8700, warm native ZX runs a scalar and a structured workload 11× and 17× faster than the portable engine, Kryon's widget scenarios take 1.2–2.0 ms per two frames instead of the removed VM's 43–73 ms, and the Sieve, Records, Hash, Vectors and Printing kernels run within 1.3–4× of C. Shared frame slots, in-place member access, dropped checks where indices and pointers are proven, direct compare branches, buffered output and recycled vector blocks get it there.
- Native code compiled for a bundle is cached on disk (`$XDG_CACHE_HOME/ziran/native`), keyed by content, CPU features and compiler build; `ZIRAN_NATIVE_CACHE=DIR` moves the cache and `ZIRAN_NATIVE_CACHE=off` turns it off.
- Native bundles keep module state across hot reload and component replacement, return records, arrays and strings from host calls, start fresh locals as zeros and, built with `zi2zx --debug`, name the source line of a trap; `zx2native --emit map` shows the same origins, and `zx2native` executables take `--fuel N`.
- `.zx` is one format: `zi2zx` and `ziran run` write and open revision-28 executable ZX only. The semantic bundle format, its VM and the TinyCC tier are removed; rebuild older `.zx` files.
- WebAssembly has one route: `zx2wasm` lowers verified ZX with a typed host ABI and a heap. Wasm modules run faster (real loops, shared frame slots, buffered printing) and run in Asyncify runtimes such as Kryon's web player.
- The portable instruction engine runs verified ZX about 4–5 times faster.
- The embedding API runs revision-28 bundles with typed host calls: records, fixed arrays, strings, slices and handles cross the boundary, `[]T` changes copy back, globals read and write by name, and components carry state.
- ZX covers every `Simd` operation, `#parallel` loops, the bit builtins, unions, `New(T)`, `free`, pointer fields, builders, owned `Text`, the remaining `Vec` operations, and long `if`/`else if` chains and case lists.
- A closed C program carries only the code it uses: module headers declare only what other files name, runtime headers keep only the helpers it calls, and the entry is C's own `main`. Kryon's example headers shrink to a third of their size or less.
- Modules take compile-time parameters with `#module_parameters(...)` and `#import "module"(NAME = value)`, and `#insert NAME;` splices a compile-time string into the module as checked source. Saved `.zir` is version 65; regenerate saved `.zir` files.
- `std/temp` adds scoped temporary storage with mark/reset, `std/context` an explicit logger, scope tag and temporary allocator, and portable facades give one import for byte text, environment, timers, randomness, mapped files, streams, worker pools, directories and threads.
- Environment, argument, binary, file, HTTP and host-byte readers return typed outcomes that name why input was refused.
- `ziran learn on|off|status` keeps a local, size-capped corpus of native builds for a learning compiler. It is on by default and silent; `ZIRAN_LEARN=off` turns it off.
- The experimental direct pipeline lowers verified ZX to static Linux x86-64 ELF files with register allocation and no libc, and `ziran capabilities --json` lists assembly targets.
- `ziran inspect` shows each statement's source and what each expression means, and a saved ZIR file from another toolchain names both versions and how to rebuild.
- The toolchain builds and runs on macOS again, on Apple Silicon and Intel.
- The website's playground works again, and its Kryon widget table compares C, Go and native ZX with fresh measurements.
- Fixes: generated C indexes slices of pointers; Go compiles `VecSlice` with mixed-width bounds and module initializers that register host-calling procedures; calls through a module alias accept types it re-exports; `std/unicode` lowercases ASCII A–Z correctly; a string constant holding `#import` is no longer read as an import; `ziran check` matches a law's returned record by its declared type; `zi2zx` rejects `--opt` on ZX input.

## [0.4.2] - 2026-11-11

- `make zx-tools` builds the experimental scalar Linux x86-64 ELF path with verified IR, inspection dumps and source-range maps; other backends unchanged.
- Run a source file directly with `zi2zx run hello.zi`; website examples use the one-command `ziran run hello.zi` flow.
- The website's target page adds six JSON and UTF-8 workloads measured on Alpha, with downloadable output and raw samples.
- JSON readers scan long unescaped strings with SIMD, preserving borrowed text, escapes and error positions.
- SIMD byte-vector loads read immutable strings with whole-access bounds checks, and multi-module SIMD programs keep their operations in generated C.

## [0.4.1] - 2026-11-11

- Portable ZX runs unchanged desktop loop bundles about 14 times faster, with records, text and arrays also improving.
- The target page adds real Kryon widget scenarios with complete checked IR; Targets stays in shared navigation with its own IR inspector.
- The target matrix compares warm execution on desktop, Android and web with raw samples; medians exclude anomalies with 1.5×IQR fences.
- WebAssembly handles omitted slice bounds and empty slices at the end of arrays.
- Fresh native builds avoid optimizing the temporary bootstrap compiler.
- Generated C includes only the headers it uses and omits empty source files.
- `ziran inspect` inspects portable `.zx` bundles, including checked modules and bytes.
- Build WebAssembly with `ziran build --target=wasm`, including Hello World programs.

## [0.4.0] - 2026-11-10

- The website gains a target matrix across C, Go, portable ZX, Wasm and checked IR, with downloads, in-browser Wasm and measured costs.
- `ziran run app.zx` discovers installed package runtime providers for host capabilities; console and graphical bundles share the command.
- `pkg paths PACKAGE...` returns ordered resolved paths as JSON after one graph validation.
- Reused compiler builds refresh embedded runtime headers by content, so restored timestamps cannot leave stale C helpers.
- Linked functions keep their copied capacities consistent with storage, preventing heap corruption after dead-code pruning.
- The parser, effect derivation, import linking, proof kernel, theorem checking and the `.zx` container run as Ziran code, with the same results.
- `#run` evaluates text of any length with builders, pointers, slices and folded loops, and shares one evaluator with `#if`, `#ifx` and `#assert`.
- `.Member` resolves against an enum imported from another module, and an imported constant can size an array.
- Record fields and enums take `#c "SPELLING"` so generated headers match shared C code; `const char *` fields compile and headers stop macro-defining constants.
- `#asm` takes slices, clobber ranges and one variant per line; `ziran run` runs them with TinyCC, bundles always run portable bodies.
- `-DZIRAN_NO_HEADER_INLINE` keeps generated C calls external, so link-time interposition such as `ld --wrap` sees every call.
- A `#target` procedure's SIMD-tier copies call that tier's `#inline` procedures; the AV1 decoder decodes 1080p frames 2–4% faster.
- A unary operator inside a binary one keeps its grouping in generated C and Go.
- Generated C proves away more bounds checks: pre-guard locals, fixed ranges, parameter fields, `else` branches, `ifx` picks; may-wrap checks stay and stored-before-read locals skip zeroing.
- Native SIMD vectors such as `s16xN` hold as many 128-bit blocks as the code handles, every width gives the same results, and `#target` picks the best instructions once at startup.
- Generated C includes only the SIMD helpers a program calls and compiles each tier in its own file; TinyCC compiles the AV1 decoder a third faster.
- The portable VM keeps `std/simd` vectors inline, TinyCC and unoptimized C run operations inline, and Go emits typed code per operation (352p AV1 decode 346 → 44 ms).
- `std/simd` adds `Simd.Sign` and `Simd.AbsDiff`, runs loads, stores, widening and 256-bit halves as single instructions, and its scalar fallback runs about nine times faster.
- Standard SIMD vectors such as `u8x16` and 256-bit forms give the same bits on every target.
- On 32-bit ARM, `f32` vector arithmetic keeps tiny values.
- `std/resample` kernels use `std/simd` instead of assembly, up to twice as fast with Wasm SIMD128.
- String constants over 4095 bytes build as strict C with escaped trigraphs, and generated C builds without warnings under `-Wall -Wextra`.
- Standard libc bindings use `usize`/`isize` sizes so they link and run on wasm32.
- `VecSlice` can view a global Vec or a Vec field, which cannot grow, be freed or be replaced while the view lives.
- `build --target=c --exe` links with Emscripten, keeping the `.wasm` file.
- Each `#load` file can store and index the same `Vec` or `Option`, and a public record with module-private field types builds in importing modules.
- Fresh `Text` in checker edge cases is freed with its block, and assigning a Vec or Text field frees the old value.
- Checking resolves constants through the lookup cache, `forall` laws check in half the time, and Breeze lowers 921 modules in under a second.
- `#reads` follows strings through field paths and marks read-only procedures and foreign calls, so `Text` passed through is freed too.
- A `Text` result only read in its statement or local is freed when its block closes; globals holding a `Vec` or `Text` can be assigned or moved.
- `std/vec` gains owned UTF-8 `Text`; `TextView` borrows, `TextCopy` copies, producers like `JsonWrite` return it, and files naming it import `std/vec` automatically.
- A local named like a C library function or Go builtin no longer hides it, and without a project `std/NAME` always loads the standard module.
- `make install-user` keeps a `~/.local/bin/ziran` wrapper and says so instead of failing.
- `for` loops, slicing and move-out work on Vec record fields; pushing or freeing while looping is rejected, and Go compiles `for` over a local Vec.
- Integer literals with separators, hex, binary and `u64` values above `s64` work in globals, constants, tables, array sizes and ranges.
- Shadowed locals such as `x := x + 5` in an inner block read the outer binding on every target.
- Generated C inlines small same-module and cross-module calls, copies arrays once, keeps one vectorizable loop exit, and honors `#inline` and `#cold`.
- Checked division, shifts and indexes run inline under TinyCC and unoptimized C, about 17% faster under `ziran run` and 24% faster at `-O0`.
- Constant tables bind across several loops, file-scope initializers and nesting, and constant arrays are read from one shared read-only copy.
- `ziran run` charges step budgets once per procedure and literal range, and portable programs use prepared function and global indices for calls and reads.
- Generated C accepts checked pointer casts to imported C callback types.

### Added
- Owned vectors support fallible reserve and resize with matching C, Go and portable behavior.
- `std/web.WebBlobBytes` snapshots file or media bytes into a browser Blob without a typed-array copy.
- Project commands accept `--module-path DIR` for generated modules; dependencies still resolve only from the lock.
- `--exe --release` builds with link-time optimization.
- `#parallel_gpu for` runs on the fastest GPU in native Linux and Android builds, falling back to CPU threads.
- Python build tools consume verified dependency artifacts, and dependency-owned artifact recipes publish declared outputs atomically.
- `std/utf8` gains bounded, repairing `Copy`; `std/text_tools` gains `TextHexDecodeInto`.
- Linux and Android hosts on x86-64, ARM and ARM64 run portable bundles as native code, cached between launches, with `#parallel for` on one worker thread per processor.
- `zx2wasm` lowers a checked program's scalars, strings, slices, globals, records and fixed arrays to one wasm32 module; other programs fail with named diagnostics.
- `BundleInstantiate` gained a WebAssembly execution tier behind a provider seam; other bundles fall back to the portable VM.
- `std/vorbis` reads a stream's channels, rate and length; `std/vorbis_linux` decodes whole streams to 16-bit PCM, linking the library only on import.

### Removed
- The Python target: `zi2py`, `--target=py`, `py:` imports and the `std/*_py` modules. Run native scripts with `ziran run --target=c`.
- The separate `zi2zx-vm` runner; `zi2zx run --vm FILE` runs a bundle on the portable VM instead.

### Changed
- Native `--exe` builds default to `-O3`, and lowering a ZX bundle to C no longer copies each read-only field.
- Compiler commands run at low CPU and disk priority and use at most half the CPUs, bounded by free memory (`ZIRAN_NICE`, `ZIRAN_JOBS`).
- Native builds run `#parallel for` regions on one thread per processor instead of four; `ZIRAN_PAR_THREADS` still chooses.
- Saved IR writes each string once and stores numbers compactly, so `.zir` files and `.zx` bundles carry about a third of their former size; rebuild format 58 files.

### Fixed
- Later lines of a multiline string keep their text instead of old type spellings.
- Portable record globals initialize fields from open-import constants.
- Caching native script runs survives compiler binaries larger than 16 MiB.
- `ziran lock` and `ziran update` resolve a commit also pinned as a source checkout, and lock one package named by branch and by commit.
- Android applications report portable execution errors in the system log.
- Artifact recipes accept up to 256 inputs.
- Add-ons can use records, functions and globals a shared library did not retain; only those bundles need format 27.
- Native C builds keep globals and constants separate from foreign library symbols.
- Bundles accept arrays of fixed arrays as parameters.
- `#parallel for` regions reject mutating nested calls and shared-slice writes; native workers see every binding their body reads.
- Saved IR keeps the result type of a call whose argument is another call with widened arguments.
- Natively run bundles reach a provider exported under another symbol.
- Go output converts a conditional's arms to its type.
- `StartProcess` and `RunProcess` open redirected files relative to the caller's directory.

## [0.3.1] - 2026-10-23
### Fixed
- Source generation preserves output errors on hosts using file-backed text streams.
- Website release links follow the installed compiler version.

## [0.3.0] - 2026-10-23
### Changed
- Portable executables and libraries use `.zx`, the `zi2zx` tool and the `zx` target; source stays `.zi`, checked modules `.zir`. Rebuild previous `.zib` programs.

### Fixed
- Go output no longer needs temporary filesystem space and reports output write failures.

## [0.2.0] - 2026-09-28
### Added
- `ziran version` (and `--version`) prints the compiler version.
- Release tags follow the compiler, so `ref = "v0.2.0"` in `ziran.toml` pins a release.

### Changed
- A clean build of the compiler is much faster and uses at most eight cores.

### Fixed
- Building `ziran` from scratch on older `make` versions no longer fails to link.

Earlier versions were tagged `v0.1.x` without a changelog.
