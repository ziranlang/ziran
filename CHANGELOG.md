# Changelog

## [Unreleased]

- Compare React DOM's server, static, test-utils and JSX runtime entries with React
  19.3.1. Draw a browser window again when a promise settles before it mounts.

- Build the package cohort with `cohort.py build --jobs N`; publishing builds four
  modules at a time and stages the same bytes as a sequential build.

- Compile Lua games to faster native code: direct calls without argument lists,
  storage reads without frames and in-place constants. Add the neutral
  RESULT_TYPE operation on every runner.

- Compare Lua `debug` (32 cases) and `coroutine` (29 cases) with recorded
  LuaJIT 2.1 output on the interpreter and native code.

- Add the neutral HANDLE_CALL operation and Lua `xpcall`. A handler sees the
  failing frames on native, core and C Wasm hosts; a web runner without the
  shared C engine stops with `SharedEngineRequired`. Check saved Lua images on
  the core and full runners without requiring clang.

- Pin `audio 1423093`: Android 9 no longer plays only the first sound of a
  process.

- Verify RichEditor middle corrections and controlled-value selection in the
  native host, browser and Android editor.

- Run the Windows host checks on GitHub's hosted runners from the mirrored
  master branch instead of the self-hosted Gitea build machines.

- Verify current headless hosts with recursive ELF dependencies, syscall and
  loader traces, matching normal output and persistent SQLite data. Require
  explicit temporary roots in remote and platform collectors.

- Check out the package publisher's full core history from a persistent bare
  mirror in the runner cache, fetching only new objects. A damaged mirror or a
  missing commit stops the job with a named error. Run the core and
  runtime-policy checks on the Alpha runner.

- Build Android AOT applications from bounded module LLVM units and immutable
  native objects with full optimization and both ABIs. Remove the generated-app
  `-O0`/no-LTO escape. Matched Diary app-only edits fall from 348–374 seconds to
  24–25 seconds; retain raw timings, cache inventories and memory measurements.

- Add explicit bundled Android runner execution for functional tests without
  app LLVM compilation, preserving the app identity, assets and both ABIs.
  Keep AOT explicit for compiler correctness, release and performance gates.

- Reuse the owning project's `build/android` staging directory under a project
  lock. Clear stale ABI outputs without removing final images or APKs, and reject
  alternate Android build directories.

- Declare the Lua guest fixture's native `rawset` dependency and match BitOp
  modules by their package URI. Use neutral sequence lengths in the browser's
  large operand check.

- Require the headless build check to use the normal build/ directory and
  preserve historical receipts when retiring private build outputs.

- Carry sub-pixel Android scroll motion between touch deliveries, so slow drags
  no longer lose the fraction rounded away in each one.

- Accept only current ZX01 captures in the Shovey and GUI benchmarks. Compare
  toolchains through an explicit baseline SDK with recorded Git history.

- Count all pinned Test262 files, language APIs and library members in coverage
  rings. Unobserved entries and type-only runtime checks remain Untested.

- Use the global `console` in JavaScript and TypeScript Hello World. Compare
  `log`, `info`, `debug`, `warn` and `error` output against Node.js 22.23.5.

- Add a remote headless-runner proof with recursive ELF dependency receipts,
  same-image output comparison and automatic cleanup. Reject hosts with display
  or input libraries before transferring runtime artifacts.

- Add streaming SHA-256 examples in all six frontends, adopt Mesh local/revocation, PDF and desktop activity examples, and retire removed Mesh APIs from the example reports.

- Exclude the build collector's own tracked journal from its source fingerprint
  while continuing to reject real source drift and stale build outputs.

- Add content-addressed native LLVM bitcode caching with a complete ThinLTO
  relocatable link, managed workers and atomic output publication. Use module
  emission for Android and Linux application builds after matched verification.
  Check function and block maxima across every emitted module unit.
  Separate each module's image bindings so app literal edits preserve unchanged
  dependency ThinLTO backend entries.

- Expose native Android text fields to system autofill, apply credentials through portable input events, and commit only on an explicit successful form submission.

- Compute the scalar math functions with ziran/math's portable libm on every
  target. The web runner's Math dispatch table is deleted; its reader runs
  the same numeric core as native, and the runtime-policy ledger drops from
  633 to 599 observations.

- Record cache state and build-specific CPU and memory measurements for native
  builds. Retain generator checks and the historical Diary image rejection
  separately from matched application build timings.

- Benchmark dependent table lookups and updates against LuaJIT. Check the
  same results on interpreted and native ZX, including deletion, growth and
  metatable hooks.

- Move Reflect and Proxy out of the engine. The ziran/javascript adapters run
  over strict object operations and delegating objects; the web runner's
  carriers are revocable host proxies, and the runtime-policy ledger drops
  from 764 to 633 observations.

- Record native build output, CPU time, memory samples and artifact hashes in
  a streamed benchmark journal. Reject source drift, failed commands and stale
  outputs, and preserve the original two-ABI Diary build reference.

- Cache native SDK and module objects independently of executable service
  preludes, and schedule native workers within CPU and memory budgets.

- Compile Android ABIs concurrently within one CPU and memory budget, sharing
  that budget with ThinLTO, linker threads and native dependency builds. Reuse content-addressed
  Android objects across apps, scope generated service preludes to entry hosts,
  fingerprint compiler binaries and report opt-in cache/phase timings. Build
  PNG profiles under separate ABI locks with compiler-addressed keys.

- Skip redundant heap checks when native code records a source line or reads
  a literal, global or captured value. Keep checks at allocations, calls and
  loop backedges.

- Skip redundant style calculations on unchanged branches during retained
  frame updates. Keep structural selectors, inherited styles and stylesheet
  changes in sync with full rendering.

- Show Shovey’s game logic replay alongside the full-game comparison, with
  separate clocks, dates and downloads. Verify each gallery preview and the
  LÖVE and terminal examples in all four languages before publishing.

- Keep Shovey’s local packages fixed across the scored and instrumented
  benchmark runs. Omit private checkout paths from the function profile.

- Delete the runtime's JSON parser and writer. Native hosts, the DOM fetch and
  module readers and the app protocol use the json module's host codec, and
  C99 programs lower JSON calls to the module.

- Honor private build directories in runtime-policy and strict-neutral checks.
  Record the remaining strict policy findings and read-only Diary update
  prerequisites separately from successful application measurements.

- Measure exact-image Clock and Printer Android startup and native render costs
  on the Moto, verify actual local interaction and reopening, and retain Diary
  installation failure without changing its installed service or drafts.

- Correlate opt-in Android gesture-up timing through runtime dispatch, scene
  publication, GPU queue supersession and EGL swap with exact capture IDs.
  Compile timing work out of normal builds and verify real producer paths.

- Retain five-process Clock Linux startup and native frame samples for the
  saved image used by its development Android APK.

- Keep earlier headless build and linking attempts when refreshing their raw
  evidence.

- Add the native Android input timing helper and offline event/capture collector.
  Bound uptime conversion uncertainty and retain superseded or incomplete
  captures; verify correlation and the disabled helper without device actions.

- Verify Lua bootstrap and shared C99 export reachability on saved ZX01 and
  native builds, including dynamic globals, startup effects, returned values
  and closures. Record image, gzip and function counts across real consumers.

- Verify native bodies for every linked function in the standalone Lua test.
  Check that both the program and its C99 library execute from the same image.

- Verify local signal events through native-built UI slots, including pointer
  activation, keyboard activation and dialog dismissal. Distinguish a mounted
  component from a root expression that constructs fresh component state.

- Preserve generic Map constructor and get types, contextual nested Maps and
  narrowing after imported never-returning calls in the TypeScript checker.

- Retain exact-image Linux startup and native frame samples for Diary and
  Printer, plus production local edit, save and reopen evidence and failures.

- Use the Lua compatibility module in guest isolation and the Shovey LuaJIT
  comparison bridge. Verify distinct table keys and production bridge strings,
  table round trips and callbacks without retired runtime Lua APIs.

- Reject retired Lua operations in the runtime, C frontend and packaged host
  providers. Check isolated execution and legacy imports with current provider builds.

- Accept ECMAScript regex escapes in TypeScript lookahead and infer required
  instance members for defaulted constructor parameter properties. Preserve JSX
  lexical boundaries and honor private build directories in SDK coverage gates.

- Preserve generic C99 signatures across portable binary imports, including
  React hook state tuples. Keep UI coverage builds in the selected BUILD_DIR
  and add exact-image Linux/Android collectors with raw startup/frame samples.
  Expose opt-in Linux native render timing without changing frame scheduling.

- Submit Android scenes published by input before running deferred native frame
  work; preserve subsequent animation captures and service updates. Verify the
  production scheduler against a 1664 ms frame stall at 60, 90 and 120 Hz.

- Verify the optional Lua compiler provider in Android ARMv7 and ARM64
  application builds. Resolve the web fixture export by name and use its
  private verifier; emit verified sample chunks for image-linker gates.

- Verify mixed TypeScript/Lua property access and callable exports through the
  Lua compatibility module, including first results, tail calls and byte text.

- Verify CUI keyboard activation through the native UI host and web semantics,
  including Space, repeated activation and focus moved between controls.

- Verify the optional Lua source-to-ZX01 compiler package through the native
  interpreter, native build and production web Wasm host. Keep the compiler
  outside the runner and leave static images independent of source files.

- Emit ordinary ZX01 f64 arithmetic for proven numeric Lua expressions and
  effect-free numeric loops, retaining explicit module calls for dynamic values.

- Keep only the latest automatic core and runtime policy checks per branch.
  Manual checks and package publishing retain their own queues.

- Compile Lua into standalone ZX01 and native programs. Verify the same image
  on the minimal core and full runner without adjacent SDK libraries. Check
  all three execution paths for dependencies on Lua or the source compiler.
  Keep coverage builds independent of the shared compiler output.

- Leave the frontends' generated dependency files out of the reported compiler
  inputs, so package publishing accepts the toolchain again.

- Link the C99, Lua, Python and TypeScript compiler frontends, like Java, as
  archives rebuilt from the current compiler headers. Reject undeclared
  dependencies between frontend packages.

- Remove the built-in Lua runtime, standard-library natives, table semantics,
  debug hooks and Lua tracing. Compatibility support belongs in ziran/lua.
  Missing native bindings report CompatibilityModuleUnavailable.

- Rebuild an ordinary changed frame once. Run a second pass for transition
  callbacks or queued updates. Keep pending editor text and selection intact
  while a floating player updates. Use explicit frame deadlines on Android
  and discard queued background frames after End, restart or foregrounding.

- Keep display compiler flags scoped to view providers so headless data builds
  do not query Xft, Pango or Cairo. Add a headless build and link evidence gate.

- Cache only Android editor overlay geometry and skip empty surface updates.
  Check inline player End/Cancel routing while composing, moving and resizing.

- Let paused and drained audio sleep. Keep queues ready to refill during
  concurrent playback and resume Android audio when new samples arrive.

- Draw oversized CSS boxes in visible cached tiles while preserving full-box
  borders, rounded corners, gradients and transformed coordinates.

- Keep floating controls above Android text fields during typing and use the
  same rounded window boundaries for drawing and touch.
- Batch repeated numeric table scans through verified calls and branches,
  preserving early exits, bounds and live function bindings.

- Move Entity record encryption, seed derivation and account backups into waozi/entity; retain portable Mesh wire APIs.

- Read value types directly in native code when the argument is copied into
  a register. Preserve the copy for later uses and respect branch targets.

- Expose monotonic time and typed password verification. Check both alongside
  SQLite and process operations in Python, TypeScript, JavaScript, Lua, C99 and Java.

- Preserve the resolved type of a promise through ZX01 exports, imports and
  generated declarations. Check the same descriptors in the SDK, standalone
  reader and browser, and regenerate the matching reference and print editions.
- Reduce work on Lua table reads while preserving indexing and error behavior.

- Keep Lua 5.1 function names in argument errors for tail calls and
  parenthesized calls. Report failed table calls at the correct field.
  Negate proven Boolean expressions directly in ZX01.

- Preserve binary data and exact 64-bit integers in SQLite results. Support
  opening an existing database read-only, bounded process I/O, atomic file
  writes and exclusive file leases through the shared providers.

- Keep private C functions, callbacks and `printf` support proportional to
  their reachable uses. Check getter result types when encoding ZX01 and
  test native IR against pinned HTTP sources on ARMv7 and WebAssembly.
- Scan the compiler cache in small resumable batches so concurrent builds
  can read it during maintenance. Recheck files before removing them.
- Use fixed entries for short Lua calls and results. Preserve call-site names
  and method argument numbers in diagnostics and seek with 64-bit offsets.

- Open Benchmarks with side-by-side ZX01 and Uxn results. Limit each menu
  to measured comparisons and check the displayed values against raw samples.

- Compare ZX01 and other runtimes on ten workloads with checked output,
  image and gzip sizes, startup time, memory use and execution timings.
  Keep all samples and identify unavailable or unsupported comparisons.

- Preserve the user's Linux window size when queued cursor, title or background
  updates arrive after a resize, preventing repeated resize jumps in Studio.

- Update the desktop module so break reminders can read idle time. Pin the
  editor fix for blank paragraphs and Windows line endings across UI modules.

- Avoid clearing compiled call frames twice. Check that compiled calls follow
  a changed function binding and release their code when the guest closes.

- Provide Lua os and io through their portable library entries and declared
  host operations, with interpreter, native and portable coverage.

- Include packaged foreground artwork in the first Linux frame while keeping
  later image decoding asynchronous.

- Reuse native runtime and provider objects after checking current sources,
  headers, compiler and options. Bound independent Lua test builds without
  changing their cases or native optimization level.

- Explore current compiler console and visual Hello World images in the public
  ZX reader. Keep comparisons factual, remove design proposals, and synchronize
  the pinned specification, decoded SDK appendix and all print editions.

- Compile Android native sources in parallel and reuse unchanged objects
  across builds, keyed by compiler, options and preprocessed source.

- Verify package images against the current ZX01 feature word, matching the
  compiler and runtime, and reject missing or unsupported feature bits.

- Rebuild all four live app images with the ZX01 format and record exact
  production byte accounting. Save 32-pair real Uxn/ZX01 program comparisons
  and eager/resident loader timings with raw samples and input hashes.

- Use the shared block and exact-text ZX01 contract in the compiler,
  runtime and browser reader. Check metadata boundaries across all consumers
  and reject obsolete feature masks. Bound inspector value storage for
  byte-sized block parameters.

- Present the current ZX01 format, app sizes and decoding behavior in the
  public comparison and print editions, without superseded design studies.
- Keep the Android keyboard connected when Enter or Backspace splits or joins
  paragraphs, so a held Backspace removes every new line and typing stays smooth.
- Emit and read ZX01 instructions throughout the compiler, runtime
  and web host. Keep diagrams and examples tied to inspected image bytes;
  reject superseded images and invalidate web hosts when linked headers change.
- Link the Lua bit library from the Lua module only where programs can use it.
  Check its interpreter and native behavior against recorded LuaJIT output.
- Measure four-byte additions using both absolute input IDs and backward
  distances in the seven-image instruction study.
- Convert Lua numeric strings in the Math adapter and correct logarithms,
  exponent handling and the modulo alias. Check both execution paths and
  track five outstanding differences separately.
- Compare image size, loading and execution across five source workloads with
  paired cold and warm measurements, private UI checks and reference outputs.
- Share repeated constants and bypass redundant jumps across ZX01 blocks.
  Use shared numeric arity and check the host random primitive separately
  from JavaScript argument handling.
- Isolate Chromium test sockets from long build paths and report early exits
  even when a signal ends the browser process.
- Compare six machines, examine file sizes before and after compression and
  print each ZX01 study independently.

- Round-trip three experimental instruction layouts and compare stored and
  gzip sizes on each of seven checked ZX01 images.

- Add a reproducible ZX01 size benchmark for seven checked images. It
  compares three storage models without changing the image format.
- Align the standalone compiler lock with the SDK’s Math, runtime and
  specification revisions.

- Honor absolute positioning inside native popovers and dialogs so adjacent
  controls keep separate hit targets when the overlay moves.

- Preserve optional parameters through slot 31 and diagnose later optional
  slots when the signature cannot fit the ZX01 mask. Accept base-4 and
  base-32 integers in the shared Math core and standalone runtime.

- Share identical ZX01 resource payloads while keeping each resource's type
  and identity. Reject the undocumented conversion alias and keep bit casts
  explicit. Align the reader's expandable sections and compare instruction
  sizes from integer arguments through return.

- Build Lua fibers through the SDK runtime mounts and link frontend dispatch
  once. Restore the caller’s error context after nested guest calls.

- Split the ZX01 specification into six tabs. Compare an addition with Dis,
  Uxn, WebAssembly, the JVM or Lua and print one comparison, one tab or the
  complete guide in A4, A5 or booklet layout.

- Install Lua callbacks only when a runtime opens Lua. Rebuild native
  providers for the updated runtime layout.

- Build the portable archive from the runtime-owned source list and rebuild
  when that list changes.
- Report conformance runner attempts separately from compilation and native
  build failures. Preserve backend results when references are unresolved.
  Use the shared numeric selector map and single-pass reductions in ZX.

- Verify SDK repository ownership, catalog membership and symbolic links
  against the recorded Git objects before core checks and full package staging.

- Check transitive package pins against clean local commits and reduce
  temporary allocations while validating and decoding ZX01 images.

- Keep the caret visible and discard stale Android selection callbacks when
  splitting or joining paragraphs. Reuse unchanged wrapped rows while typing
  and focus tall fields directly when activated through accessibility.

- Correct the SDK repository map and restore the conformance test link to
  the pinned ZX01 specification.

- Offer separate cover, front and back PDFs in the ZX01 booklet print dialog.
  Keep all three in the same sheet order as the full A5 booklet and provide a
  reusable page selection helper in the print module.

- Publish the portable JavaScript Math and Object adapters as an explicit SDK package. Preserve compiler-defined namespace order, reject retired Object selectors across readers, and share typed numeric primitives across native and web execution. Add six-frontend examples and saved-image adapter, realm, linkage and numerical checks; retain the outstanding runtime policy debt. Integrate the Java frontend parser archive in the native compiler build.

- Load packaged Android ZX images directly from the asset buffer, removing the
  host's full-image allocation and read copy while preserving eager validation
  of every function before native binding. Add opt-in startup phase timing.

- Render scene textures larger than GPU limits as full-resolution tiles, preserving
  linear filtering, clipping and paint order, including long Android text masks.

- Remove the unused legacy Shovey download from the public website.

- Read ZX01 with diagrams, a byte-by-byte example and a searchable reference
  from the standalone specification. Preview, print or save A4 pages, A5 pages
  or an A5 booklet on A4 using the shared PDF and print modules.

- Keep Android paragraph edits in order when the keyboard sends Enter,
  Backspace and text together. Restore the cursor after each split or join.

- Organize the compiler by frontend, semantic analysis, code generation and
  driver. Use one source list for the SDK and standalone compiler builds.

- Let Android keyboards delete consecutive blank paragraphs with Backspace.
  Restore the cursor after each join and clear stale composition on success.

- Switch between six languages and three runnable source examples on the homepage,
  getting started guide and examples page. Copy source or terminal commands.

- Pin the independent compiler at `src/compiler` and initialize it in SDK builds.

- Pin the portable ZX loader, execution engine and host ABI in `zx-runtime`.
  Existing SDK source paths link to the independent runtime repository.

- Pin the standalone ZX01 specification, wire headers and conformance suite
  in `spec/zx-spec`. Initialize the submodule before building the SDK.

- Let Android defer scene redraws while the native editor displays text changes.
  Keep the pending editor refresh scheduled.

- Route Python tracing through portable compatibility calls; retire its runtime
  guard shortcuts and automatic integer representation conversion. Reject old
  selectors when decoding saved images.

- Preserve validated typed operands when importing saved images, and carry
  declared C export signatures into TypeScript source imports. Honor explicit
  public names on C enum literals when generating descriptors and bindings.

- Pass swipes from focused Android fields to their scrolling parent at the
  field edge. Measure styled input with the same fonts used for drawing.

- Keep trailing spaces on the current line and move Android input to the new
  paragraph before accepting another edit after Enter.

- Use the table sequence border for Lua `#` and array arguments. This fixes
  Shovey exiting while loading the board on Android.

- Keep the insertion line visible when splitting tall text fields inside
  scrollers. Ignore stale Android selection frames during composition.
- Align Android taps with the rendered scene after keyboard resizes, including
  the last visible row of bottom navigation.

- Give both headless Wasm execution modes the same 2 MiB interpreter stack,
  so large array and call operand buffers do not overflow the default 64 KiB
  stack. Verify a 5,200-element C99 interop consumer in headless Chromium.

- Preserve callable signatures and properties together in public ZX01 type
  descriptors. Validate the optional properties reference as an exact earlier
  object record in both production and the standalone C99 checker.

- Add approximate solar and lunar longitudes and lunar phase in `ziran/time/sky`.
  Convert Python floats for imported numeric parameters while preserving object
  identity in dynamic arguments.

- Preserve anonymous type names and relocate imported descriptor child offsets
  when linking saved ZX libraries, avoiding a Java binary-client compiler crash.

- Keep Python argument binding, negative array indexing and length dispatch in
  the frontend. Retire ZX01 selectors 14 and 22 and check saved images against
  CPython across the core, web and native executors.

- Share pure C99 callable signature and legacy intrinsic wire declarations with
  the independent ZX01 checker. Validate revision 1/2 calls, closures, argument
  packs, operand roles and exact result proofs without loading the SDK runtime.

- Freeze C99 coverage execution artifacts and reject reports without verified frozen evidence.

- Lower TypeScript reads and writes of Lua tables in the frontend, preserving
  zero-based indexing, distinct string keys and explicit length fields.

- Lower C99 complex arithmetic and float-component narrowing to typed ZX operations, with host-C99 and same-image regression checks.

- Lower Java numeric conversions, binary32 rounding and integer products to
  Java-owned portable C99 bodies instead of JavaScript Math calls. Compare
  boundary behavior with the JDK and all three current-image executors.

- Export the canonical ZX01 specification and wire conformance sources through
  a deterministic manifest. Build the C99 checker and valid/malformed fixture
  suite independently of the SDK, preserving exact source hashes and limits.

- Scan tracked and non-ignored SDK module sources while respecting local deletions and pinned revisions.

- Keep the original Linux Pacer measurements and save-failure observations with the guest benchmarks.

- Move Lua chunk compilation into the optional compiler frontend and retire
  160 resolved runtime observations from its former include chain. Preserve
  the original measured source paths in the December 16 module benchmark.

- Shorten the quick start to one ZX01 example. Move command-line, runner and
  web development instructions to [the CLI guide](docs/cli.md) and
  [the web guide](docs/web.md).

- Share value-free C99 scalar operations and exact decimal/radix conversion
  through the math core, reusing portable binary rounding from bytes. Guard
  integer helpers against nonfinite inputs and correct large integer roots.

- Share pure C99 import/capability declaration validation between production
  and the independent wire scanner, preserving provider scopes and host ABI.
  Check packed signatures, exact operation names, duplicate bindings and
  bounded `host.bind` references with revision 1/2 conformance fixtures. Retain
  SSA types to check load/store/memory operands against the shared wire schema.

- Move Lua math bindings into the Lua compatibility module. Decode resident
  function bodies on demand for `string.dump`. Remove the 70 resolved runtime
  findings so the policy check catches their reintroduction.

- Read graph-inspection descriptor tables with the shared ZX01 reader,
  including function optional-parameter masks, so valid typed images keep
  their import table aligned.

- Share C99 dominator and SSA-availability checks between the production
  reader and independent wire scanner. Check neutral operands, edge arguments,
  reachable blocks and later-serialized dominating definitions with standalone
  graph-oracle and malformed-image fixtures; retain intrinsic policy validation
  in the production reader until its operand schema is separated.

- Keep exported Linux PDFs and collected print files in the user’s Documents
  folder with private permissions and a unique name for each export.

- Share a standalone C99 public-descriptor reader between the ZX01 loader and
  independent framing scanner. Require references to actual earlier record
  starts and exports to record starts; check revision 1/2 fixtures without
  changing wire identity or linking compiler/runtime internals.

- Move Python range materialization and exact integer summation into portable
  frontend code. Retire ZX01 selectors 18 and 23 in both readers.

- Handle Python numeric conversions and absolute value in the frontend.
  Validate conversion results and exceptions before calling numeric primitives.
  Retire ZX01 selectors 35 and 36 in the readers and native traces.

- Preserve explicit Python surrogate code points across ZX01 literals, string
  operations and slices. Move string methods and conversion call paths out of
  the runtime and retire guard selectors 26 through 29.

- Benchmark Jungle Academy on Linux with the same ZX01 image in the interpreter
  and native AOT runtime, checking illustrated screens and saved progress.

- Retire compiler operation directories after native compiler startup,
  compilation and linking failures, while preserving any previous executable.

- Keep text composition intact during edits, avoid duplicate input conversion,
  and limit Android editor touches to the visible field above navigation.

- Check current ZX01 wire framing with an independent C99 consumer using the
  shared definitions, documented vector, malformed images and saved C99/TS
  programs, without linking compiler or runtime internals. Separate the shared
  wire declarations into a C99-only header without changing image bytes or IDs.
  Share neutral memory shape rules and reject malformed selectors/results/counts
  with both readers; execute the same memory image on core and TypeScript.
  Put host file-loading declarations in the platform interface, keeping the
  portable archive and its public runtime headers free of filesystem loaders.

- Require a language-neutral ZX runtime across build inputs, linked archives,
  headers, interpreter, native/AOT helpers and web execution. Add a policy-debt
  ratchet, a strict completion check that remains failing while debt exists,
  gate regression tests and independent C99 numeric correctness checks.

- Share exact finite binary64 summation through the language-independent C99
  math core. Check it against exact rational sums and saved C99/TypeScript
  consumers, while keeping unfinished JavaScript Math adapters explicit.

- Name the current encoder, reader and operation metadata consistently for
  ZX01, preserving numeric identifiers and wire bytes. Keep the compiler-only
  encoding interface under `src/compiler`.

- Keep compiler and linker scratch inside managed external cache directories,
  clean it on success and failure, and honor explicit `make -jN` limits inside
  the compiler cache worker pool.

- Build the standalone ZX archive without OS file mapping or the launch digest
  store. Keep resident image memory borrowed unless the host supplies a release
  callback, and check header length before reading the revision. Add focused
  saved-image checks with an independent archive consumer and document the
  remaining compiler/runtime/provider boundaries.

- Initialize binary-loaded Lua module globals before publishing them to the
  collector; exercise collection before invoking loaded closures.

- Keep the pinned clang-format environment in the external Ziran tool cache
  for source formatting, gallery generation and Android constants. Ignore
  local Python analysis caches in the checkout.

- Move saved benchmark evidence to `tests/benchmarks/suites/`, guest opens
  observations to `tests/benchmarks/guest/`, and the ZX image specification
  to `docs/zx/image.md`. Update readers, generators and live links.

- Build compiled and interpreted frames with the shared untyped entry when a
  function's every parameter accepts any value, skipping the per-call
  parameter loop and by-value frame copy in the checked entry.

- Keep Lua binary chunks loadable by preserving their module and host-library
  references, and allocate the loaded chunk's globals.

- Materialize a fresh, unused rest spread directly as its final array while
  retaining variadic packs for partial spreads and converting applied absent
  elements to undefined.

- Require measured web visits in the GUI benchmark self-check and reject
  unknown apps or variants before any private-browser work starts.

- Treat portable Promises as Promise-class userdata when indexed from Lua and
  keep their prototype methods receiver-separated. Build Lua concatenation
  directly from its formatted pieces instead of a temporary byte-value array.

- Accept the documented `--output` option in the Shovey harness and apply
  the same publication checks as `--json`.

- Avoid extra Lua callback frames for calls, method calls and truth tests.
  Preserve tail calls, multiple results and single evaluation of comparisons.
- Copy a single spread array directly, preserving missing elements as
  undefined and keeping callback arguments independent of return packs.

- Verify that each replacement kernel in the native backend benchmark actually
  runs, including kernels that the compiler could otherwise call directly.

- Measure scrolling and typing in a populated Diary editor, exercise the
  Material UI dialog in Chromium and reject incomplete GUI benchmark visits.
  Average the middle two browser samples for even-sized medians.

- Read short Lua argument lists directly, including empty and expanded
  return values. Keep typed argument conversion and callable tables intact.

- Handle numeric Lua arithmetic and comparisons directly. Preserve numeric
  string conversion, NaN ordering and custom table operators.

- Preserve live registers across typed loop stores and apply memory writes
  only after all guards pass. This fixes xterm losing its text decoder.

- Avoid a second argument array for Lua calls with up to three arguments
  when no conversion is needed. Preserve nil arguments and multiple returns.

- Share C function bodies between direct calls and callbacks when every
  parameter and the result use `zx_value`. Skip redundant Lua table helpers.

- Show Shovey’s rendered loading and solve times alongside the seven-pair
  Linux comparison. Keep campaign phase timings tied to the exact game report.

- Avoid copying Lua arguments twice and preserve the receiver in tail calls
  to methods. Handle zero decimals and eighteen-digit exponent steps without
  reading past the input or dividing by a missing scale factor.

- Keep compiled loops with typed arithmetic or memory access in native code.
  They still poll for garbage collection on each backward jump. Dynamic loops
  remain eligible for runtime tracing.

- Follow reachable guest calls when checking cleverWASM external workloads.
  An unproven execution path now excludes the sample from scoring.

- Accept canonical quiet NaN constants in the cleverWASM adapter. This fixes
  the matrix solver crash while retaining checks for unsupported NaN payloads.

- Verify the saved WASM-4 timings and linker speedup against the original
  framebuffer checks. Correct the sample count to 180 timed samples per runtime
  with 128 repetitions in each sample.

- Check the public Shovey charts and both downloads against the verified capture.
  Local browser checks now report that they ran on localhost.

- Count only drawing work in the WASM-4 linker check. Reset and checksum
  calls can no longer hide a draw that skipped numeric execution.

- Compile eligible typed integer loops and C memory accesses to WebAssembly in
  the browser. Check global bindings on entry and preserve unsigned results,
  memory growth and errors across calls.

- Show Wine only for benchmark suites with a measured Windows compatibility run.

- Restore historical benchmark files and link each Shovey comparison to its
  original downloads. The report index now includes all 162 cleverWASM inputs
  and distinguishes the archived build from current results.

- Restore the Shovey benchmark charts and campaign breakdown. The December 17
  report keeps its original bytes and shows which build was measured.

- Mount the Material UI benchmark apps in ZX windows and serve the generated
  native module and WebAssembly files. The download totals now include both
  files when the compiler emits them.

- Serve native-module web resources and line-buffer standalone web stdout.
  A web build with native providers now loads in Chromium: the core
  benchmark serves `client.wasm` and `client-native-module.mjs`, and C
  executor print output reaches the console as whole lines instead of one
  entry per write, matching native stdio.

- Render the selected MUI and CUI example on the first frame in JavaScript,
  C and Lua. Accept `zx_value` C views and resolve package-qualified includes
  in the framework examples.

- Restore the CUI reference and interactive examples. ZX01 now reads the
  read-only field flags its compiler emits for typed surfaces and continues
  to reject reserved bits.

- Document the [UI component and host migration plan](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/2026-12-18-ui-boundary-migration.md),
  including how to remove private host access from the LÖVE adapter and verify
  native controls across renderers.

- Start Linux windows without a text input method. XIM is an optional system
  service: when `XOpenIM` fails or the input context cannot be created, the
  window now opens with a warning on stderr and typing resolves through the
  keyboard encoding directly instead of aborting the application. Composed
  input keeps using the input method whenever one is available.

- Launch applications without re-verifying their image. The launcher maps the
  `.zx` file, checks its sha256 against the digest recorded at install or the
  first checked launch, and decodes each function the first time it runs;
  a matching digest skips the checks entirely. Compiler inspection, module
  loading, tests and downloaded guests keep the fully checked load.

- Switch the web target's UI to the C renderer. Web builds now run the same C
  UI core as every other target on a WebGL canvas, with a DOM semantics mirror
  (a real `body`-rooted accessibility tree) for readers and assistive tech.
  The old TypeScript scene renderer, its frame/dialog/pinch/popover/three
  hosts and their tests are gone; document queries made mid-render resolve
  against the previous frame like a live DOM, `portal="body"` content hangs
  off the mirror's body element, failing images dispatch onError to bound
  handlers only, and view transitions deliver their onUpdate on the web as on
  native.

- Rename the image format to ZX01. Images start with the magic `ZX01` and
  revision 1, `--target zx01` selects it and settings are named `ZIRAN_ZX01_*`.
  Package descriptors declare `"imageFormat": "ZX01"`. Readers reject ZX04
  images with a clean error; rebuild them from source.

- Keep presses on an open select menu inside the menu. An element beneath it,
  such as a draggable list row, no longer captures the press or takes hover, so
  clicking an option selects it instead of activating what lies under the menu.

- Link JavaScript RegExp to the 16-bit PCRE2 10.49 library on every target,
  including Android, Windows, the portable `libzx.a` and the WebAssembly C
  executor. The new `ziran/pcre2` core module pins the unmodified upstream
  sources with a module-owned build configuration, replacing the Linux-only
  `dlopen` of the system library and the error every other target raised.

- Print Python floats with CPython's shortest round-trip repr from the shared
  `math` digits core, and format uncaught errors in each language instead of in
  the runtime: Lua keeps its standalone messages through the Lua library, and
  Python prints CPython's final exception line and exits with SystemExit codes
  through the new `floats` and `system` entries of `ziran/python`.

- Keep Python integer results free of negative zero in multiplication, floor
  division and negation, including guarded fast paths, packed loops and LLVM
  traces; take abs() of big integers; and raise CPython's ZeroDivisionError
  messages for integer and float division, modulo, divmod and zero raised to a
  negative power.

- Draw web views with the shared WebGL 2 renderer through the C UI core in the
  WebAssembly C executor, replacing the DOM view renderer. A transparent
  semantics layer mirrors the C accessibility tree with its roles, names,
  states and geometry for assistive technology and browser automation. Its
  text fields carry IME, selection and clipboard like Android's EditText, DOM
  focus follows the C keyboard focus, and pointer, touch, keyboard and
  assistive activation reach the same C paths as on native.

- Give the shared GPU renderer an optional `damage_region` host callback that
  receives each frame's physical repair rectangle, or the whole surface on full
  frames, before any GL work.

- Lay out absolutely and fixed positioned inline elements as blocks outside
  their parent's text, and stretch an absolute box between its top and bottom
  insets. Inline `<label>` text activates its control, Tab selects the text of
  the single-line input it focuses, an `<img>` without `src` is an empty image
  box instead of failing the view, and an SVG `<title>` is metadata rather than
  an unsupported shape.

- Keep the text of uncontrolled inputs and textareas. A field without `value`
  starts from `defaultValue` and keeps what the user types across rebuilds on
  Linux, Android and the web, with or without an input handler.

- Add `onDocumentKeyDown` to UI elements: it receives every key that the
  focused element's handlers leave unhandled, like a document key listener, on
  every host. MUI Snackbar's Escape close uses it.

- Draw SVG `<text>` with its `x`, `y` and `text-anchor`, scaled by the view box
  and painted above the SVG's shapes, as MUI StepIcon numbers need.

- Support the CSS `lh` unit and `field-sizing: content`: a textarea sized to
  its content grows and shrinks with its wrapped lines between its minimum and
  maximum height, as MUI TextareaAutosize expects.

- Add `onClickOutside` to UI elements: a click whose target lies outside the
  element calls it on every host, as MUI ClickAwayListener and Autocomplete
  expect.

- Apply `<style>` elements in a view as stylesheets after the program's own,
  and drop their rules when they unmount, as MUI GlobalStyles expects.

- Support `position: sticky` with a top inset: an element stays at the top of
  its nearest scrollport, or the page, while it scrolls, never leaves its
  parent box, and paints above the content that scrolls under it.

- Accept the table `display` values: `table-row` and `table-cell` lay out like
  `<tr>` and `<td>`, and tables and row groups as blocks, so MUI tables built
  from other elements keep their rows.

- Keep persistent popovers in the accessibility tree while a modal dialog is
  open, since they stay above it and keep their input.

- Pace Android frames from a display clock on the ZX runtime thread. The VM
  frame, scene capture and render submit run once per vsync without a UI
  round trip; a frame that overruns its vsync starts the next changed frame
  at once, and the UI thread only applies editor, accessibility and system
  bar updates.

- Add one linear memory per runtime with typed load, store and memory operations
  in the interpreter, native code and web runtime. With ZIRAN_C99_LINEAR=1, C99
  functions run over it with no boxing; core benchmarks reach about 1.04 times
  cleverWASM, down from over 100 times.

- Repaint only damaged regions of Android GPU surfaces. The presenter reports
  EGL_EXT_buffer_age to the shared renderer, limits each frame to its repair
  region with EGL_KHR_partial_update, presents partial frames with
  eglSwapBuffersWithDamage, keeps the renderer's last frame across scene
  replacements, and forces full frames only for new or resized surfaces.

- Repaint only changed regions of Linux windows: the X11 host reports the EGL
  buffer age to the shared renderer and presents with the damaged rectangle.

- Run async functions, await, Promise jobs and timers in the WebAssembly C
  executor. Images that use them link the ZX scheduler on Asyncify fibers; the
  browser host drains jobs after each call into Wasm and wakes at the next
  timer, `setTimeout`, `setInterval` and `queueMicrotask` work without a DOM,
  and timer exceptions and unhandled rejections reach the page like browser
  ones. Asyncify adds about 0.5 MB of Wasm (150 KB gzip) and nearly halves
  interpreter call speed, so images without async keep the plain build.

- Read Linux X events on a dedicated thread that owns the display. The app
  thread runs the VM, layout and scene capture and receives copied input;
  window, clipboard and drag requests run on the X thread, exposures redraw
  the retained GPU scene without waking the app, and frames are submitted to
  the render thread without waiting for it.

- Lex JSON.parse input with the shared `json` RFC 8259 rules that the native
  JSON provider also uses, keeping the runtime's fast path, messages and
  error positions.

- Lower scalar C functions to typed ZX registers and direct native typed calls,
  with no boxing of integer or floating-point values; recursive Fibonacci runs
  about 40 times faster and within 1.5 times of cleverWASM.

- Cache Android GPU captures across frames. Text runs become density-sized
  coverage masks keyed by font, size, weight, style, spacing and text, drawn as
  glyph images in any colour; colour-glyph and decorated runs stay RGBA. Raster
  images upload once per decoded bitmap with fractional object-fit UVs, tinted
  images use a mask, SVG rasters are keyed by their path data, and CSS boxes and
  shadows raster at the display density.

- Open the Linux GPU context on its render thread while the app starts, and
  keep cached text masks as shared GPU images on identity-keyed glyph pages, so
  unchanged text makes no copy, pixel hash or upload.

- Format JavaScript numbers with the shared `math` shortest-digits core, so
  `Number#toString`, `toExponential()`, string conversion, JSON and numeric
  property keys always use the shortest round-trip spelling (for example
  2**-24 as 5.960464477539063e-8) without the host `printf` or locale.

- Convert Float16Array, DataView float16 and `Math.f16round` values with the
  shared `bytes` IEEE-754 core used by Python `struct`, replacing the
  runtime's own binary16 code.

- Run Android ZX apps on a dedicated runtime thread. The UI thread forwards
  copied input, IME text and lifecycle events and never waits on app handlers
  for touch, hover, keys outside an editor, Back or memory trims; editor state
  returns with each frame, and owner checks guard every runtime entry point.

- Present Android apps through a GLES 3 SurfaceView on a dedicated render
  thread. The runtime thread captures each changed scene with Android's own
  text, CSS, image and SVG painting on device-pixel-aligned textures, caches
  text masks across frames, and Three views draw in the same context without
  readback. The EGL context survives Surface loss.

- Resolve JavaScript Date local wall-clock times with the shared `time` zone
  policy: repeated times take the earlier instant and skipped times move
  forward, as `UTC(t)` requires, instead of the host `mktime` guess.

- Draw Linux windows through the shared GPU renderer. A dedicated render
  thread owns an EGL GLES3 context on the window and presents retained scenes,
  so unchanged frames make no GL calls. Text masks, decoded images, SVG and
  GTK appearance rasters and Three frames are captured once into GPU
  resources. The X core, XRender and pixmap drawing paths are removed.

- Compute JavaScript Date and Temporal calendar days with the shared `time`
  Gregorian core, removing the runtime's own leap-year, month-length and day
  search code and its UTC dependence on the host `gmtime`.

- Emit Lua numeric `for` bounds that are number literals directly, without
  the runtime coercion operation; other bounds keep Lua's checks and errors.

- Name the function debug, scope, chunk environment and dynamic tail-call
  operations `debug.info`, `debug.scope`, `env.cell` and `tail.dyn` instead of
  Lua-specific names. Operation numbers and existing images are unchanged.

- Read and write storage documents as bytes through a value service on native,
  Android, Windows and web providers, keeping the existing at-rest format so
  cached packs stay readable and no hex conversion runs in ZX.

- Run JavaScript BigInt, Python int and Temporal nanosecond arithmetic on the
  shared `math` big-integer core instead of the runtime's own limb code.

- Deliver HTTP download chunks to ZX as byte arrays through a value service on
  native, Android and web hosts instead of hexadecimal text, so downloads no
  longer spend each frame decoding hex on the UI thread.

- Keep TypeScript types out of ZX images. Export records hold only a name,
  a slot and an optional callable signature, and the string pool keeps no
  declaration text. `ziran build` writes public types to the `.zx.d.ts` file
  beside each image, binary `.zx` imports are checked against that file, and
  emitted `export declare` declarations parse as top-level declarations.

- Run Lua `math.random` on the shared `math` generator and Lua string patterns
  on the shared `text` byte-span matcher. Lua keeps its seeds, one-based
  indices, captures, errors and replacement policy in its adapter.

- Run Android provider work that must reach the main thread through one
  bounded rendezvous that a UI waiting on the ZX runtime services, so file
  pickers and print dialogs never time out against the runtime thread.

- Use the shared `text` casing core for JavaScript string casing, RegExp
  code-point scanning and CSS uppercase text, removing the runtime's own
  Unicode case tables.

- Add a shared retained GLES3 UI renderer. ZX scenes are captured into
  immutable, self-owned GPU batches with glyph and image atlases, rounded and
  elliptical clips, shadows, bounded opacity layers and Three views composited
  in the same context without readback. Unchanged scenes submit no GL work and
  textures are reused across scenes by content. Hosts can share refcounted
  images between scenes without copying, hashing or uploading them again.

- Add bounded runtime/render executors and independent pure worker queues with
  explicit task ownership, ordered calls, drain/join teardown and desktop TSan
  stress coverage.

- Report double taps as `event.detail` 2 on every ZX click target, with the
  platform double-tap distance for touch, and add `window.keepScreenOn`,
  which Android honors and other hosts decline.

- Preserve live String methods, constructor changes and iterator behavior in
  native and portable execution. Pass ordered-map policy through shared Python
  dictionary modules while observing aliases and foreign writes.

- Preserve exact integer projections across browser numeric moves, calls and
  control-flow joins, avoiding repeated conversions in drawing loops while
  retaining bounds checks and specialization guards.

- Keep reused browser numeric registers in their original integer signedness
  until a mixed join needs a double, carry integer constants across moves and
  drop assignments that no later read reaches. Drawing loops no longer call
  JavaScript for remainders, and every WASM-4 drawing workload runs faster.

- Avoid frame construction for proven numeric LLVM leaf calls, preserving live
  callee guards, stack limits, debugging, collection and original entry counters.
  Retain matching callee hints across control-flow joins.

- Prepare Three animation lookup names once per model and avoid temporary roots
  for numeric revision reads while continuing to observe every live pose change.

- Compile bounded groups of numeric functions for downloaded ZX01 execution,
  preserving live function guards, original call counters and cancelled mapping
  lifetimes without passing live runtime storage to the compiler worker.

- Accept Python float objects in colorsys conversions through shared numeric
  validation, preserving the existing conversion results and argument errors.

- Compile guarded numeric calls directly between ZX01 native bodies while
  preserving closure identity, boxed return values, GC roots and call counters.

- Present Android touch and contact changes before the same frame service update.
  Preserve continuous update cadence and cancel deferred updates on lifecycle changes.

- Reuse immutable embedded Three image handles when a model is opened again,
  avoiding repeated texture decoding and upload while keeping poses independent.

- Limit unlit skinned Three meshes to active texture coordinates when their
  materials need no vertex colors, fog, dashes or tone mapping. Preserve alpha
  masks, blending and color conversion while reducing Practice frame time.

- Admit guarded JavaScript Map get/set loops to the optional LLVM loop compiler,
  preserving receiver identity, method replacements, accessors and late coercions.
  Measure complete process costs separately from generated loop entry spans.

- Retain Python dictionary synchronization callbacks across observations, avoiding
  repeated bound-function allocations while preserving native Map scans,
  foreign writes and protected exception recovery.

- Verify benchmark captures against their frozen SDK, harness and baseline inputs,
  recording later checkout changes separately so development can continue during
  the full cleverWASM comparison.

- Specialize Three shaders by mesh capabilities, share rigid lighting programs
  and skip zero-weight skin influences. Reduce first-use shader work while
  preserving lighting order, rendered pixels and synchronous GLES/WebGL frames.

- Remove superseded ZX03 backend and benchmark guides and document the
  comparison harness against the current ZX01 LLVM pipeline. Keep historical
  changelog evidence linked to its original revision.

- Upload Three camera, lighting and fog state once per shader program in each
  frame. Preserve per-object matrices, materials and custom uniform overrides
  across native GLES and WebGL rendering.

- Reuse each C99 function's stable static-storage handle across branches and
  loops, while preserving live global values, pointer aliases and initializer
  callbacks in portable, native and web execution.

- Read Android 3D frames directly into presentation bitmaps, removing an extra
  full-frame copy while preserving pixel layout and Canvas composition. Align
  public UI module dependencies with the current shared UI implementation.

- Reuse Android label paints, font metrics and small SVG drawing data across
  frames. Skip empty box calls while preserving shadows, fills and borders.

- Keep persistent floating popovers above dialogs and transient menus on native
  and web, with pointer access and the dialog's keyboard focus boundary preserved.

- Keep native caret and selection changes local when a field has no selection
  callback. Preserve pending edits and password masking without rebuilding the
  entire screen on selection notifications.

- Paint positioned image and badge children inside native buttons while preserving
  button taps. Resolve their anchors against the final button dimensions, including
  naturally sized controls.

- Include native image decoders for UI programs using the dynamic assets service
  or explicit AVIF decoding, so runtime AVIF resources paint without static imports.
  Keep headless assets consumers free of UI dependencies.

- Refresh exact live properties and child values in mounted subtrees with
  explicit binding frames on native and web. Preserve ordinary reconciliation
  for structural changes and keep input, event and accessibility state current.

- Reuse optimized Android ThinLTO objects across builds with a bounded per-project,
  per-ABI cache. Invalidate changed code and options without reducing optimization.

- Show Android Three frame reuse, GLES submission, pixel readback, bitmap
  copying and Canvas recording separately in system traces.

- Allow composed apps to register image providers across the signed handle
  namespace instead of failing startup after four image-producing modules.

- Add explicit scene-only Three frames with retained geometry and canvas paint
  storage, live pose/camera/material updates, and matching picking. Preserve
  ordinary UI rebuilds for structural, layout and accessibility changes.

- Merge selected Android service content providers into app manifests, resolving
  final package authorities and rejecting conflicting app-owned declarations.

- Register the public OCR module with bounded C99 date/ink geometry, real
  Linux/Android recognition providers, and six-frontend validation examples.
  Share ruled print geometry across native/Android painters and expose portable
  export collection with preview-only paper stock colors.

- Reuse Android drawing geometry for clips and transforms, and expose frame
  updates and painting separately in Android performance traces.

- Draw WASM-4 lines and bitmap text through shared packed framebuffer words,
  preserving clipping, drawing colors and cartridge memory layout.

- Count benchmark workloads as matched only when both runtimes complete every
  timing pair. Keep execution failures unpaired even when compilation and
  correctness validation succeeded.
  Time identical repeated drawing batches on both sides of the WASM-4 comparison
  to avoid zero samples at browser timer resolution; retain raw elapsed totals
  and verify repeated output against a single call.

- Keep C99 integer tables packed when only unused functions need pointer or
  floating-point storage. Preserve tagged storage for live objects, including
  shared data referenced from another translation unit. Read and write numeric
  typed-array elements without allocating property strings for each index. Native
  code checks fixed `Uint32Array` bounds and detachment before direct access.
  Numeric properties on maps and sets now use the same keys for reads and writes.

- Compile browser numeric loops and their direct callees together. Track
  integer arguments and shared storage across branches so a drawing loop can
  enter WebAssembly once without crossing the JavaScript boundary per pixel.

- Route Python `_compat_pickle` and `_opcode_metadata` through shared typed
  modules with reproducible CPython 3.13.5 tables. Verify both inventory members
  against CPython in portable and native execution and through all six frontends.

- Share ordered cached-hash key storage through Records and route Python
  dictionary construction, lookup, mutation, copy, views and mapping patterns
  through one C99 adapter. Preserve native Map aliases and compare callback
  behavior with CPython.

- Refresh cleverWASM and WASM-4 charts from complete frozen captures with
  current samples, checksums and execution diagnostics. Make the ZX01 wire
  specification self-contained and remove obsolete experiment summaries from
  the current implementation and measurement guides.

- Keep proven numeric and boolean register types across branches and loops in
  native builds. Remove redundant range checks on sums and differences of
  32-bit operands while preserving dynamic conversions and debug hooks.

- Require ZX01 for package entries, including packages without an explicit
  `imageFormat`. Check each image header before accepting the artifact.

- Show current benchmark measurements without historical progress cards or
  experiment selectors; commands accept ZX01 only.

- Consolidate the ZX image specification into the single current document
  `docs/zx/image.md` and render it as `site/docs/zx.html`. Remove the
  archived specification pages, the version explorer and all archived
  version references from the site and guides.

- Draw the ZX specification figures from decoded images: the source-to-host
  pipeline, every word of the 132-byte reference vector by table, text, export
  and function records, and instruction headers byte by byte. The docs
  generator compiles a one-function library, checks each table boundary,
  function record and instruction against `ziran inspect --graph`, and takes
  the magic and revision from the decoded files.

- Optimize LLVM bodies containing 8,192 through 16,384 instructions for size.
  Preserve the existing optimization limit for larger bodies. Paired Linux
  tests reduced 256-bit arithmetic time by 13.7% and Base64 time by 6.8%;
  uncached packaging took longer.

- Preserve exact array, object and normalized numeric result types in the shared
  graph encoder and reader. Allow proven boxed arguments on direct calls while
  retaining parameter signatures, coercion effects and SSA dominance checks.

- Lower constant 32-bit shifts of 64-bit C99 integers to word moves and sign
  or zero extension. Cover signed shifts and single evaluation of arguments
  with side effects on the three ZX executors.

- Bind class-assigned Python functions while preserving unbound builtin values.
  Share portable property, staticmethod and classmethod constructors across six
  frontends and verify class behavior against CPython on three execution paths.

- Let portable UI wheel handlers consume input without rebuilding through
  `{handled:true,changed:false}`. Add absolute `{scrollY:number}` frame results
  with retained native scroll painting, clipping and input geometry, plus web
  parity. Preserve legacy wheel booleans and normal frame update modes.

- Verify compiler headers in their owning SDK submodules when staging packages.
  Reject changed gitlinks, edited inputs and untracked headers. Enforce a
  module's declared image format during build, staging and package verification.
  Build App Links against its exact SDK RPC peer so both packages can move
  to ZX01 together while earlier registry revisions stay immutable.

- Keep Markdown image resolver declarations consistent with pending image values
  and refresh exact peer pins. Generate example helper declarations from their
  C99 exports when checking source imports.

- Preserve Tcl double widget option values and delete array slices with normalized
  bounds and strides. Verify both Python regressions against CPython, including
  invalid slices and numeric-looking strings that must remain strings.

- Add separate Gnumeric XML, ODS and XLSX format reports alongside CSV and TSV.
  Link checks to schema fields and specification clauses, separate import from
  export and keep unsupported XLSX export visible as untested.

- Preserve Requests lazy chunk state, join raw content through shared Bytes,
  and close or release raw connections without changing cached consumption state.
  Add cached decoding and connection lifetime comparisons across frontends.

- Preserve NumPy removed-attribute mutation errors and expose s_/index_exp
  through shared Python slice values. Retain the fixed compatibility inventories
  and distinguish focused checks from the complete regressions.

- Add portable libGDX collections, UTF-16 text, colors and headless records
  through shared C99 modules, with 30 verified examples across six frontends.
  Pass 3,030 of 14,986 pinned APIs (20.22%) on ZX, native, portable and web.

- Bound ZX01 scope-exit clearing to scratch slots that can retain values across
  branches and loops, including parallel-copy snapshots. Preserve portable image
  bytes and GC roots; the targeted native Base64 median fell by 15.0%.

- Add configurable MIME databases through the shared HTTP C99 core and Python
  `mimetypes` compatibility, with licensed CPython defaults and six-frontend
  Linux/Web validation. Preserve wide BLAKE2 integer parameters and exact
  decimal Python integers, including zero through optimized loops.

- Size native images from cached encoded dimensions and their natural aspect
  ratio, honoring authored dimensions, automatic sizing, CSS aspect ratio and
  maximum width. Resolve inline image percentages against their containing line
  once and relayout automatic dimensions when a live image source changes.

- Share Python slice construction and sequence bounds with the portable C99
  slice entry, including custom subscription, assignment and deletion keys.

- Give Python generator catch bindings distinct names so nested handlers and
  context managers compile while preserving exception state and finalizers.

- Support manual cover/front/back print passes with explicit single-sided
  settings and cover typography independent of the first interior page.

- Add portable two-finger pinch events with stable contact identities, focal
  zoom, cancellation and a smooth return to one-finger panning on native and
  web hosts. Avoid repeated visibility layout probes while a frame is queued.

- Format C99 `size_t` integers with `%z` in the shared narrow and wide output
  engine, preserving Python slice argument counts and normal width and precision.

- Keep pending Markdown image resolvers out of host image elements and render
  their actual resources when ready, including cached documents. Let multiple
  original images share the existing seven-handle, 96 MiB Graphics pool; verify
  pending and ready native pixels, authentication, pool bounds and slot reuse.

- Support full-page illustrations with positioned image layers and soft caption boxes in native print previews and PDF exports.

- Move Workbook file checks out of public coverage and keep CSV and TSV
  conformance separate. Share formula edits, decimal patterns and CSV document
  import between the spreadsheet providers and direct module callers.
  Decode Lua UTF-8 input before handling CSV fields and sheet names. Align
  CSV and Process package pins with Text and Bytes for Workbook.

- Decode authenticated SVG image records through the shared Graphics API on
  native and web hosts. Verify the canonical architecture diagram with real
  platform decoding and painted pixel checks in the same portable application.

- Add private native menu action regression coverage for icon and label clicks,
  pointer-enter rerenders and dismissal before dispatch in portable and native builds.

- Add streaming Python `_blake2` over one portable C99 BLAKE2b/BLAKE2s core,
  preserving keyed, salted, personalized and tree parameters, independent copies
  and repeatable digests. Compare CPython 3.13.5 across six frontends and hosts.

- Align the built-in Time, JSON, Files and HTTP package peers with the verified
  shared Text core, and pin the shared 3D math extraction in the SDK.

- Add explicit IANA TSV parsing and formatting with literal quotes, equal
  record widths, nonempty fields and terminated lines. Keep the existing quoted
  tab-delimited API and RFC 4180 profile behavior separately verified.

- Pass all 652 official CommonMark 0.31.2 and 677 published GFM 0.29-gfm examples
  through the shared Markdown C99 core with exact spec HTML. Pin complete
  corpora, extension protocols and licenses; distinguish Marked API regression,
  mixed-document reference differences and prose requirements not yet inventoried.

- Render full CommonMark/GFM documents through the portable UI Markdown views,
  with shared HTML parsing, document typography, relative destination callbacks
  and a bounded cache that keeps current navigation and image handlers. Native
  flow preserves inline controls and wrapped link hit regions; shared list
  markers honor inherited CSS, explicit ordinals and reversed ordering.

- Match NumPy 2.x removal diagnostics for ndarray itemset, newbyteorder and ptp.
  Verify 705 comparisons on seven paths and descriptor defaults on Linux,
  native and Chromium; retain the fixed 605-name inventory and remaining gaps.

- Read Python descriptors once in getattr and suppress AttributeError for
  hasattr and getattr defaults while preserving other exceptions and identities.

- Preserve Python read-only property assignment and deletion errors, including
  explicit object attribute methods, without evaluating property getters.

- Expose portable C99 property deletion through the existing shared reflection
  primitive, preserving non-configurable properties and avoiding accessor reads.

- Initialize user exception subclasses through the shared exception registry,
  preserving constructor arguments, subclass identity and `super().__init__`.

- Add interactive benchmark charts with paired latency, ranked parity gaps,
  searchable workloads and keyboard access to actual samples. Keep the current
  65-workload comparison separate from historical experiments and show missing
  measurements without speed claims. Reference IANA TSV and RFC 4180 directly;
  keep quoted dialect and native workbook path evidence outside standard credit.

- Add streaming Python `_sha3` SHA3-224/256/384/512 and SHAKE128/256 over
  the shared portable C99 crypto sponge, with independent copies and repeatable
  digests. Compare rate boundaries with CPython 3.13.5 and exercise six frontends.

- Extend portable Vector2/Rectangle by 45 signatures; 101/14,986 measured using
  262 probes for each Java/TypeScript frontend on ZX, native, portable and
  Chromium, plus six-frontend mutation/identity checks.

- Move the stable links v1 protocol into the public app module: portable C99
  registry, scoped provider services, receipt polling/replay, generic installed
  discovery and explicit-view session edits. Preserve legacy ABI names and wire
  bytes. Decode UTF-8 Lua byte strings before scanning shared JSON text.
  Declare the existing Material button title property in its typed interface.

- Add linked NumPy nested iterators through existing C99 cursors and scalar views.
  Verify 696 NumPy and 307 Requests comparisons across all seven required paths.
  Keep the public inventories and remaining compatibility gaps visible.

- Resolve Breeze's exact Host peer closure from immutable package sources.
  Expose the shared streaming SHA-256 header to extracted C99 packages and
  link the Host service registry once when its native descriptor supplies it.

- Fill ordinary dense array slots directly after checking live bounds,
  descriptors and prototypes. Preserve coercion and setter effects, frozen
  arrays and partial failures. Verify Node comparisons in three execution paths
  and pass all nine existing core output, work and timing budgets.

- Keep Python JSON errors independent of unrelated buffer and iteration helpers.
  Preserve diagnostic and hook results across portable, native and browser runs.
  With the dense array fill fix, all nine existing core budgets pass; the time
  workload uses 6,200 objects against the 6,117-object baseline.

- Preserve Python exception causes, implicit context, reraising and the active
  exception across handlers, context managers and finally blocks. Verify against
  CPython, including `sys.exception()` and `sys.exit()`. Keep iterator class
  identity without loading bytearray buffers for ordinary iteration.

- Cover binary HTTP execution, exact response bytes and invalid request bodies.
  Yield polling through host timers so browser fetch callbacks can complete.

- Retain immutable expressions through encoder hash collisions so separately
  compiled shared modules have the same graph across roots and import orders.
  Verify actual Markdown binary composition and independent TypeScript/C99
  consumers, live getters and rejection of incompatible APIs or function bodies.

- Reuse the shared JSON reader for Requests numeric and object hooks, decoder
  options and Python JSON error fields. Verify 307 Requests comparisons and
  recheck 661 NumPy comparisons across six ZX frontends and Python native.
  Retain the public inventories and documented compatibility gaps.

- Export CUI operations from a portable C99 entry with generated declarations.
  Verify all six frontend consumers and the 20 browser interaction checks.

- Serialize recursive public type names in their own module, independently of
  the compilation entry. Preserve public types from C declaration sources and
  private, imported, mutual and generic type closures across binary imports.
  Check both build/import orders and reject incompatible shared signatures.

- Share Markdown document parsing between direct callers, Marked and editor views.
  Add explicit RFC 4180 CSV operations and separate measured format, library API
  and native workbook coverage.

- Retain checked warmups, process duration and ZX01 build stages in Linux
  comparisons with cleverWASM. Validate these timings separately from the five
  warm calls per process used for the score.

- Align the exact dependency revisions in 38 module manifests with the SDK’s
  pinned module commits.

- Reuse caller storage for 64-bit results from eligible private C99 functions.
  [Paired runs](https://git.waozi.xyz/ziran/ziran/src/commit/fe4ec5dc777f15f695c3f72eafae9c6df887b7cc/plans/zx04/migration.md#private-c99-return-words) reduced warm
  medians by 28.9% for 128-bit division and 19.1% for 256-bit arithmetic.

- Pass 64-bit arguments to eligible private C99 functions as two words.
  In a [four-program check](tests/benchmarks/suites/wide-arguments.md), warm medians fell
  29.5% for 128-bit division and 14.6% for 256-bit arithmetic.

- Add eleven validated pairs to a [separate 76-input comparison](tests/benchmarks/suites/cleverwasm-expanded.md).
  The original 65 measurements and their score are unchanged. For the eleven
  added workloads alone, the geometric mean of warm median ratios was
  225.21×. The site shows these pairs separately.

- Record first calls, warm calls, process times and ZX01 build stages for the
  [same 65 paired workloads](tests/benchmarks/suites/cleverwasm-returns.md). The geometric
  mean of warm median ratios was 211.93×, compared with 238.06× previously.
  cleverWASM remained faster on every warm comparison.

- Keep the two words of a 64-bit C99 result in registers across small static
  helper calls. In a [four-program comparison](tests/benchmarks/suites/wide-returns.md),
  xxHash64's median time fell 15.4% and its image grew by 7,520 bytes.

- Rebuild all 65 paired workloads after the C99 changes. The geometric mean
  of warm median ratios was [238.06×](tests/benchmarks/suites/cleverwasm-wide.md),
  compared with 277.79× previously. cleverWASM stayed faster on every pair.

- Keep non-addressed 64-bit C99 locals in two registers and remove unused
  object allocations. Across [three allocation-heavy programs](tests/benchmarks/suites/wide-locals.md),
  the geometric mean of warm median times fell 67.3%.

- Remeasure the same 65 valid workloads against cleverWASM. The geometric mean
  of ZX01 to cleverWASM median ratios fell from 509.43× to 277.79×. Keep all
  97 unpaired cases visible in the [report](tests/benchmarks/suites/cleverwasm-recheck.md).

- Reuse primitive Number values in shared numeric-view conversions. Six frozen
  numerical workloads improve 6.4% in warm calls; linked TSX/C99 improves
  10.4% from launch to exit, and adaptive guest warm actions improve 3.8%.
  Preserve live DataView lookup, conversion effects and buffer checks. See
  `tests/benchmarks/suites/numeric-conversion.md` for matched evidence and limits.

- Reuse scalar runtime operations and Lua string indices across dynamic compiles.
  Preserve rollback and binary-load invalidation; cover repeated compilation,
  retained closures and failed parses in the runtime regression suite.

- Accelerate large shared SHA-256 updates on x86 processors with SHA instructions.
  Verify boundary lengths and incremental updates against independent digests.

- Record the correctness-only recheck of 40 formerly incorrect cleverWASM cases:
  34 validated outputs and six packaging timeouts. Keep the full corpus open.

- Add a shared C99 JSON reader with raw-number and ordered-member callbacks,
  neutral grammar diagnostics, configurable literals and bounded nesting.
  Preserve reserved object keys as data. Include clients in all six frontends.

- Bind distribution and optional Walt capability to portable application images.
  Select excluded package entries before loading connector code, retain policy
  through source/binary locks, and reject mismatched Android image reuse.
- Allow owner-signed purchase-intent routes with bounded ASCII provider names.

- Preserve Python built-in iterator type names and stable class identity across
  list, tuple, string, byte, dictionary, set and range iterators. Keep generator
  and custom iterator identity.

- Preserve Python `JSONDecodeError` message, document and Unicode position fields
  for direct construction and invalid `json.loads` input. Share the C99 error
  helper with compatibility adapters.

- Speed up paired `Uint8Array` reads and writes in LLVM-compiled applications
  and embedded guests. Reuse proven unsigned indices for dense arrays.

- Replace Modules with Core in the website navigation, linking to the shared
  core directory and marking its module pages as the current section.

- Accept Java lambdas with multiple parameters from a source functional interface,
  including explicitly typed parameters and captured values.

- Keep package downloads running while data arrives, including transfers longer than
  a minute. Abort stalled connections without replacing the installed packages.

- Add [`zxv_new_map`](docs/c99.md) for ordered key-value pairs in portable C99.
  Python now preserves the identity of collections and class instances
  returned by JSON decoder hooks, including through saved methods.

- Show the Ziran capybara and wordmark in large link previews when sharing
  the homepage on X and other Open Graph clients.

- Document the [ZX01 system](https://ziran-lang.org/zx) and link its wire
  reference and decoder example. Show the [cleverWASM comparison](https://ziran-lang.org/benchmarks?compare=cleverwasm)
  with the full Linux run and separately selectable, matched follow-ups.

- Share clipped forward and reverse index ranges through `math/range`.
  Python buffers use the same C99 arithmetic and preserve nested view writes.
  Add a [worked example](examples/core/math.ts) and six frontend clients.

- Preserve unsigned integer ranges through ZX01 loop headers and joins.
  Removing redundant shifts cut AOT time by 3.8% across [three core
  workloads](tests/benchmarks/suites/word-loops.md) by geometric mean.

- Reduce integer memory calls in the cleverWASM benchmark adapter. Record
  [Huffman and LZ4 improvements and four slower core cases](tests/benchmarks/suites/wasm-integer.md).

- Make NumPy `ndindex`, `ndenumerate`, `nditer` and `flatiter` stateful and
  preserve bounded `fromiter` consumption. Share slice ranges with Python
  buffers. Compare 661 cases on all six frontends and Python native, plus
  105 focused same-image Linux/Chromium observations. Keep the
  605-name inventory and remaining iterator/scalar gaps explicit.

- Skip unused literal allocations in C99 method and service calls. Speed up
  numeric method dispatch and native byte order access in DataView. Record
  [21 paired ZX01 and cleverWASM measurements](tests/benchmarks/suites/wasm-core.md).

- Support `%f` and `%F` in portable C narrow and wide output. Mixed formats
  such as `%.0f of %d` now include the entire message and its correct length.

- Lower numeric binary32 rounding directly in LLVM and expose shared DataView
  buffers to C99. Record [16 paired memory workloads](tests/benchmarks/suites/wasm-views.md)
  against cleverWASM, including three ZX01 regressions.

- Detect UTF-16/32 and BOM-prefixed JSON in Requests through shared strict
  byte decoders. Compare 275 cases on all six frontends and Python native,
  plus 29 same-image Linux/Chromium observations, with the 118-name inventory
  unchanged. Expose neutral UTF-16/32 decode errors through the bytes core.

- Use the shared binary32 rounding operation for C99 floats. Correct unaligned
  reads, writes and float bit patterns in the [Wasm benchmark adapter](tests/benchmarks/suites/wasm-memory.md).

- Report all 162 [ZX01 and cleverWASM workloads](tests/benchmarks/suites/cleverwasm.md)
  on Linux. Show 65 matched results and 97 unpaired cases, compare the original
  60 separately and reject reports with missing ZX01 execution evidence.

- Count Lua UTF-8 bytes and terminal cells correctly in the shared text module.
  Package HTTP browser providers with their `host-suspension` feature intact.

- Omit unused LLVM helper operands in packaged and in-app ZX01 code. The
  [Shovey rules library](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/llvm.md#zx01-helper-operands) shrank by 80 KiB.

- Preserve the supplied argument count when TypeScript calls a bound C99
  export with optional parameters. The callback can distinguish an omitted
  argument from an explicit `undefined`.
- Escape control characters in Python and Lua coverage observations so a NUL
  in a JSON error document survives comparison with CPython.

- Keep popovers and their actions visible above focused Linux text editors while preserving the caret and selection.

- Check direct C source imports in SDK examples against the generated package
  declarations. Validate the hosted examples with each frontend's entry type.

- Reuse numeric and boolean results of Lua byte classifiers that call one
  verified helper. Check live bindings and captured values on every lookup.
  The [176-level replay](tests/benchmarks/suites/scalar-calls.md) used 9.5% less CPU
  time for moves across ten alternating pairs.

- Start pinned ZX01 guests portably and allow standard Android debug hosts
  to opt into [adaptive execution](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/adaptive-guest.md). After input,
  compile hot bodies with the shared LLVM backend, publish between calls and
  cancel outstanding work on close or memory pressure. Verify execution and
  signed updates on ARMv7 and cross-link the compiler for ARM64. Keep the
  first input portable and require concentrated work within a host call
  before loading LLVM. Repeated lightweight taps stay portable.

- Resolve six window imports in Linux and browser UI images. Unsupported
  requests return false and unavailable state or configuration calls raise
  named errors. Preserve explicitly unbound Linux services during packaging.

- Share JSON validation between the raw member reader and the new
  `json/diagnostics` entry. The [worked example](examples/core/json.ts) shows
  how to locate a trailing comma before merging settings. All six frontends
  use the same C99 scanner and report offsets in UTF-16 code units.

- Preserve call signatures and named properties together in TypeScript
  intersections. Check both when assigning functions with metadata, including
  NumPy functions imported from C99.

- Match NumPy array copy choices, inferred dtypes, range construction, selected
  callable adapters and ufunc metadata against NumPy 2.2.4. Record 581 passing
  comparisons across six ZX frontends and Python native: 576 of the fixed 605
  names exercised, with 29 untested. Keep lazy iteration and remaining behavior
  visible as gaps.

- Match Requests multipart preparation, status aliases, session header removal,
  live response properties and binary bodies through shared HTTP and bytes
  primitives. Share JSON grammar diagnostics and preserve Python error attributes,
  including codepoint positions. Record 242 passing comparisons across six ZX
  frontends and Python native against pinned Requests 2.32.3, retaining the 118-name inventory and
  documenting behavior still unverified. Compare one Python Requests image on
  Linux and Chromium interpreted JavaScript, compiled JavaScript and C/Wasm,
  including binary multipart wire bytes and caught transport errors.

- Preserve proven 32-bit operations across ZX01 block edges and when linking
  saved modules. Keep private C99 pointer owners and offsets in module slots
  while checking the current backing storage at each access.

- Check ZX01 integer operations, mutable views, callbacks and an embedded guest
  against independent outputs. Compare native lowering on fixed images and
  record per-module execution counts in the [typed report](tests/benchmarks/suites/typed.md).

- Defer Unicode classification in Python `repr` until a character needs it.
  Programs that never use this operation can start on the C/Wasm runtime
  without loading a regular expression engine.

- Consume lazy C99 iterators in Python lists and loops when `__iter__` returns
  the iterator itself. Preserve the current position after `next()`.
  Align `itertools`, `functools` and `operator` with the same Python revision.

- Show which input files changed when a coverage run stops while preparing
  the compiler and runtimes.

- Convert objects returned by JSON-marked C callbacks to Python dictionaries,
  including nested objects and saved method calls. Preserve keys such as `$type`.

- Align the file, ZIP and Python package dependencies used by NumPy and random.
  Document how to check shared dependency revisions before updating the SDK.

- Align Python, random and secrets with the same crypto and bytes revisions
  used by the SDK.

- Verify staged ZX packages with `zxpm verify --staged DIR` before installation.
  The verifier checks bundled files in place. `--directory` still checks the
  extracted files of an installed package.

- Register the HTTP client as seven shared C99 exports. Preserve binary request
  and response bodies on native hosts and share a portable multipart writer.
  Exercise validation from all six frontends and all seven exports on native
  loopback. Align HTTP and urllib peer pins. Browser guest calls suspend through
  Fetch and resume once in interpreted JavaScript, compiled JavaScript and C/Wasm.
  Verify binary transport, errors, cancellation and disposal on real loopback.
  Android device behavior is untested.

- Document how to refresh one SDK example across six languages while keeping
  unrelated results and detecting missing runs.

- Read explicitly exported constructor fields from Lua while preserving function
  indexing errors and metatables. This exposes shared exception metadata.

- Compile all six frontends against one verified SDK snapshot per Python library
  coverage run, including Requests and NumPy.

- Highlight native dropdown options across the full row as the pointer moves.
  Clicks use the same bounds, including in scrolled lists.

- Paste PNG images through `ziran/clipboard` on X11 and in browsers. The
  shared paste API also returns text and X11 file selections.

- Preserve Lua numeric byte-view access through shared modules. Share ASCII and
  Latin-1 decoding between Requests and Python codecs through the bytes core.

- Render full 480 by 120 styled terminal scenes without exhausting native scene
  storage. Keep large paint indices intact and allocate render scratch by use.

- Make [ZX01](docs/zx/image.md) the default portable image for the SDK.
  Compact instruction headers reduce download size. Rebuild ZX03 apps and
  native packages from source. Use `--target zx01` or the default `zx` and
  the `ZIRAN_ZX01_` prefix for JIT, training, profile and AOT cache settings.
- Reuse validated Lua predicate results across identical consecutive numbers
  in read-only scans. In the [176-level replay](https://git.waozi.xyz/ziran/ziran/src/commit/fe4ec5dc777f15f695c3f72eafae9c6df887b7cc/plans/zx04/migration.md#repeated-lua-predicate-inputs),
  median move CPU time fell 1.9% with all final boards unchanged.

- Speed up read-only numeric table scans in portable and compiled execution.
  Lower Lua tests, argument reads and adjacent field accesses in the LLVM backend.

- Add a [core directory](site/core.html) with runnable examples, expected output,
  API signatures and six-language source links for every core. Check package roles
  and example coverage. Document [how to reuse and add modules](modules/compatibility.md).

- Stop TypeScript type-argument lookahead at enclosing expression delimiters,
  so comparisons before callbacks with escaped regular expressions compile.
- Replace `zx2c` and generated application C with LLVM IR. Native builds
  require Clang. `ziran emit-native` accepts saved images and standard input,
  supports `--functions-only` and rejects output that aliases the input.
- Use ZX function signatures for argument conversion and multiple results.
  Preserve the ZX03 encoding and leave untyped and extra arguments intact.
- Share CRC32, Base64, MD5, SHA-1, SHA-256 and IEEE 754 conversions between
  raylib and the core C99 modules. Hash inputs in blocks using fixed scratch space.
- Create Python exception classes on first use and share their identities across
  Python helpers and direct library imports.
- Return actual Tk dialog choices in the shared message box module. Verify No
  and Cancel from all six languages and record build hashes for each run.
- Inline small private numeric helpers in the shared compiler before writing
  the portable image. Rebuild from source to use the optimization on every
  target. Existing ZX03 images remain compatible.

- Keep declared external services distinct from missing required providers
  when running ZX images. Resolve Java module calls such as `Library.wait(id)`
  separately from instance monitor methods.
- Import TrueType and OpenType fonts as binary resources for print previews.
  Expose the Kanban command result to library callers and let audio clients
  inspect recording state without starting the microphone.

- Honor embedded app closure during a service request. Stop further broker
  calls immediately and discard pending views, callbacks and command replies.
- Reduce repeated Lua call overhead for numeric checks involving modulo and
  division. Recheck captured table fields before using cached results.

- Share the native ZX document, symbol registry and network checks with React.
  Resolve absent DOM properties consistently across callers and expose Linux
  inline HTML, browser safe-area measurements and network state.
- Handle both absent host values in Mesh sync. Decode encoded image handles
  through the Linux bitmap provider for QR scanning.

- Decode byte strings at explicit text conversions and declared text parameters,
  preserving binary call values. Support Lua calls to Promise prototype methods
  and accessor-backed host objects.

- Print and preview two-column illustration grids with separate, wrapped captions.

- Resolve all 169 remaining mismatches in the pinned TypeScript 7.0.2 sample.
  All 3,195 programs now agree on acceptance or rejection, and all 2,380
  rejected programs match on diagnostic codes, locations and order. All 16
  import and declaration checks pass.

- Preserve TypeScript key constraints across generic reads and writes, infer
  mapped callbacks and generator results, and check overloaded functions,
  class receivers and circular declarations at their source locations.

- Refresh Python coverage to 588 passing ZX and native cases, including 428
  portable JavaScript cases. Add array, abstract-class, complex-number and
  fraction checks; preserve all 549 previous results and the pinned inventory.
  Exercise 469 of 686 tracked features and keep 217 untested.

- Preserve binary strings across ZX call arguments and results, including
  LÖVE gzip compression and decompression from every frontend.

- Report the excess key in a tagged TypeScript object literal without a
  second, less precise assignment error on its enclosing declaration.

- Exercise JIT code retirement across exceptions, recursive calls and shutdown
  in the [optional backend experiment](https://git.waozi.xyz/ziran/ziran/src/commit/7619585a4f94aac1cdf66183aa711588f6550b83/plans/zx04/reentry.md#retiring-a-live-entry).

- Use the same ZX entry and export rules when linking and running images.
  Scripts with an unused default export slot no longer pull in unrelated
  host services. Preserve Buffer method overrides, typed array access in
  Lua and mixed Java `Object[]` values across library calls.

- Exercise Requests against a local HTTP server through all six ZX
  frontends and a native Python build. Share HTTP transport and system
  certificate discovery with other Ziran modules.

- Speed up Number remainder in the portable executor and guarded native loops
  for small positive sums and exact unsigned integers. Preserve negative zero,
  fractional operands and coercion behavior. See the [measurements](https://git.waozi.xyz/ziran/ziran/src/commit/7619585a4f94aac1cdf66183aa711588f6550b83/plans/zx04/reentry.md#remainder-and-call-costs).

- Extend the [ZX backend comparison](https://git.waozi.xyz/ziran/ziran/src/commit/7619585a4f94aac1cdf66183aa711588f6550b83/plans/zx04/reentry.md) with original
  Wasm and native C controls, recursive callbacks, exceptions, garbage
  collection and an experimental switch from portable to compiled calls.
  Production execution defaults are unchanged.

- Fit multilingual captions and cover titles beneath booklet illustrations.
  Keep chapter headings distinct and support unnumbered back covers in both
  native previews and PDF exports.

- Refresh raygui measurement provenance after all 61 existing comparisons
  pass again on ZX, portable JavaScript, packaged Chromium and optimized
  native execution. Preserve every prior result and the pinned inventory.

- Refresh raylib coverage to 612 passing comparisons on ZX, optimized native
  and packaged Chromium, with 513 portable JavaScript comparisons. Add real
  clipboard text/image transfer and event-waiting checks; preserve all 608
  earlier results and keep seven of 619 API functions unscored.

- Resolve resource IDs from browser programs before web paint services use
  them. Allow web apps to preload many startup assets in a single request.

- Bound disposable compiler caches to 8 GiB, trimming eligible old entries to
  6 GiB while preserving concurrent jobs, recent entries, source trees, package
  downloads and stable outputs. Apply a configurable cache filesystem reserve.
  See [compiler cache retention](docs/compiler-cache.md).

- Preserve type exports when TypeScript namespaces reopen and merge ambient
  namespace members with enums. Report conflicting declarations at their
  names and emit recursive private types for declaration consumers.

- Accelerate read-only `Uint8Array` scans in the portable executor and
  generated C. Recheck the view on every batch and validate the range once
  for proven unit-stride loops. Add an optional [comparison
  of typed C, LLVM and Cranelift](https://git.waozi.xyz/ziran/ziran/src/commit/7619585a4f94aac1cdf66183aa711588f6550b83/plans/zx04/native-probe.md) on one ZX image.

- Refresh TypeScript inventory coverage to 2,141 passing cases: 1,313
  programs on ZX, portable JavaScript and native execution, plus 704 checker
  contracts and 124 matching rejections. Preserve all 2,126 previous results
  and the same 1,966-feature inventory.

- Add a [core directory](site/core.html) with direct C99 checks and Linux
  and browser client results for nine shared modules. Link their consumers
  to compatibility reports and check cycles, adapter dependencies, copied
  functions and performance regressions. Share string building between CSV
  and JSON and diagnostic formatting between time and i18n through `text`.

- Add `openPinnedEmbeddedFile` on Linux and Android. Check the guest image
  digest before initialization and its app ID before enabling broker calls.
  Record the [Android guest measurements](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/portable-guest.md).

- Eliminate redundant 32-bit masks and shifts before writing ZX images
  when signedness and possible bits prove the result unchanged. Preserve
  observable conversions and mixed BigInt errors. Record the C99, TypeScript
  and Shovey measurements in the [ZX01 plan](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/word-ranges.md).

- Refresh the full TypeScript diagnostic measurement to 169 exact mismatches,
  down from 176 with no new regressions. Keep all 3,195 corpus inputs,
  report 2,223 matching rejection comparisons and preserve 16 passing
  declaration checks.

- Refresh TypeScript inventory coverage to 2,126 passing cases: 1,309
  programs on ZX, portable JavaScript and native execution, plus 704 checker
  contracts and 113 matching rejections. Preserve all 2,105 previous results
  and the same 1,966-feature inventory.

- Refresh the full TypeScript diagnostic measurement to 176 exact mismatches,
  down from 195 with no new regressions. Keep all 3,195 corpus inputs,
  report 2,216 matching rejection comparisons and preserve 16 passing
  declaration checks. One previously rejected input now matches reference
  acceptance.

- Refresh Python coverage to 549 passing ZX and native cases, including 389
  portable JavaScript cases and new getopt, reprlib and quopri checks.
  Preserve all 524 previous results; exercise 460 of 686 tracked features
  and keep 226 untested.

- Refresh TypeScript inventory coverage to 2,105 passing cases: 1,302
  programs on ZX, portable JavaScript and native execution, plus 704 checker
  contracts and 99 matching rejections. Preserve all 2,067 previous results
  and the same 1,966-feature inventory.

- Refresh the full TypeScript diagnostic measurement to 195 exact mismatches,
  down from 203 with no new regressions. Keep all 3,195 corpus inputs,
  report 2,198 matching rejection comparisons and 3,118 matching first
  diagnostics or acceptances, and preserve 16 passing declaration checks.

- Refresh Raylib coverage to 608 of 619 APIs passing on ZX, native execution
  and packaged Chromium, adding final-mix processor attachment and removal.
  Preserve all 606 previous results and 513 portable JavaScript cases;
  keep 11 APIs untested.

- Refresh the full TypeScript diagnostic measurement to 203 exact mismatches,
  down from 221 with no new regressions. Keep all 3,195 corpus inputs,
  report 2,190 matching rejection comparisons and 3,118 matching first
  diagnostics or acceptances, and preserve 16 passing declaration checks.

- Refresh Python coverage to 524 passing ZX and native cases, including 364
  portable JavaScript cases and new contextlib, copyreg and graphlib checks.
  Preserve all 507 previous results; exercise 457 of 686 tracked features
  and keep 229 untested.

- Refresh TypeScript inventory coverage to 2,067 passing cases: 1,294
  programs on ZX, portable JavaScript and native execution, plus 704 checker
  contracts and 69 matching rejections. Preserve all 2,021 previous results
  and the same 1,966-feature inventory.

- Refresh the full TypeScript diagnostic measurement to 221 exact mismatches,
  down from 256 with no new regressions. Keep all 3,195 corpus inputs, report
  2,172 matching rejection comparisons and preserve 16 passing declaration
  checks. Two previously rejected inputs now match reference acceptance.

- Refresh Raylib coverage to 606 of 619 APIs passing on ZX, native execution
  and packaged Chromium, including controller mappings, monitor names and
  clipboard writes. Keep all 513 portable JavaScript cases passing and
  13 APIs untested.

- Refresh saved raygui coverage with 61 passing packaged Chromium cases,
  preserving the existing ZX, portable JavaScript and native results. Verify
  the same application image and all required browser artifacts.

- Preserve X11 window IDs across the first frame. Decode PNG clipboard
  selections in raylib on Linux, including incremental X11 transfers.

- Support raylib gamepad vibration on SDL and browser controllers. Add
  separate Linux checks for X11 handles, clipboard reads and event waiting.

- Process the final raylib stereo mix before master volume on Linux and in
  browsers. Compare callback order and duplicate removal with raylib 6.2.
  Check frame pacing over three frames, including time spent polling input.

- Resume synchronous ZX calls after browser clipboard transfers and event
  waits. Check UTF-8 replacement, PNG ownership and delayed input against
  raylib 6.2. Read X11 output measurements and clear borrowed window IDs on
  close. Verify rotated image text and stereo diagnostics separately.

- Refresh Python coverage to 507 passing ZX and native cases, including 347
  portable JavaScript cases. Exercise 454 of 686 tracked features and keep
  232 untested. Preserve all 498 prior case results.

- Apply raylib gamepad mappings to SDL and browser controller input. Read
  permitted display names and write UTF-8 clipboard text. Expose native X11
  window handles and SDL clipboard reads on Linux.

- Run all 513 offscreen raylib checks in packaged Chromium alongside ZX,
  portable JavaScript and native execution. Verify the packaged image and
  record the browser artifacts in the coverage report.

- Compare raygui control state and rendered pixels in packaged Chromium.
  Check that the browser and ZX interpreter use identical application images.

- Refresh Raylib coverage to 603 of 619 APIs passing, including managed-window
  transitions and real browser URL opening. Keep 16 APIs untested.

- Reuse identical literals and pure typed expressions within a basic block
  when writing portable ZX images. Preserve mutable reads and callback order.

- Document the [ZX01 proposal](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/README.md) and the criteria for
  changing the portable format, choosing native backends and retiring ZX03 code.

- Share URI splitting and path resolution through `text`. Add named URL
  results, byte conversions and fragment removal to Python `urllib.parse`.

- Keep existing X11 window content visible during resize and acknowledge the
  latest window size without requesting outdated dimensions during a drag.

- Generate Python `secrets` tokens and version 4 UUIDs with host randomness.
  Support hexadecimal decoding and grouped output for Python byte buffers.
  Resolve direct TypeScript imports for all eight entries in `python` and
  `python-random`.

- Stream and copy MD5, SHA-1 and SHA-2 hashes and keyed HMACs in Python.
  Generate name-based UUIDs with `uuid3` and `uuid5`.

- Match Python exceptions by class identity and follow secondary base classes
  in exception handlers, `isinstance` and `issubclass`.

- Freeze Python SDK imports with coverage builds and verify their contents
  before and after each run so concurrent edits cannot mix source versions.

- Build and traverse WSGI request URIs, iterate file streams and preserve
  duplicate response headers with Python `wsgiref`.

- Read GNU message catalogs and evaluate plural rules with Python `gettext`.
  Run `sched` events with an explicit clock and delay function.

- Keep the receiver of saved Python built-in methods, support `list.clear()`
  and convert XML-RPC timestamps to local time.

- Parse XML incrementally with Python Expat callbacks and ElementTree.
  Read and write XML and binary property lists with `plistlib` and encode
  and decode XML-RPC messages with `xmlrpc.client`.

- Honor Python `print()` options on files and custom streams and support
  nested redirection with `contextlib.redirect_stdout()`.

- Store byte records in `dbm.dumb` files and persist Python objects with
  `shelve.Shelf`. Match Python byte string quoting and join byte buffers.

- Read and reconstruct Python source with `tokenize`. Preserve Unicode
  columns, encoding declarations and nested f-string fields. Check ambiguous
  indentation in token streams, files and directories with `tabnanny`.

- Fix recursive Python `fileinput` iteration and honor `__iter__` on
  objects that also provide an ordinary `next()` method.

- Read and write PCM recordings with `wave` and convert UUIDs between
  text, integer, field and byte representations.

- Work with ZIP, Python zip applications and tar archives. Copy streams
  and directory trees with `shutil` on the portable filesystem.

- Read and write Python pickle data with binary protocols 3 through 5.
  Preserve shared containers and cycles, check frame boundaries and expose
  byte offsets through `pickletools.genops()`.

- Preserve decimal coefficients and trailing zeros in Python arithmetic.
  Support local precision, rounding modes, signal flags and exact conversions
  between decimal values and fractions.

- Add Python collection protocols, sequence and mapping mixins, and live
  dictionary views. Support custom iterators and preserve their identity.
  Convert UTC timestamps, format time tuples and parse dates with numeric
  offsets using the shared calendar implementation. Parse signed infinity,
  NaN and Unicode decimal digits in `float()` and reject malformed inputs.

- Read TOML and INI files with Python `tomllib` and `configparser`. Parse
  IPv4 and IPv6 addresses and networks with `ipaddress`. Add Windows path
  operations, recursive globbing, file comparisons, multi-file input and
  source line caching. Preserve equal-key order when sorting sequences.
  Share abstract class checks and normal quantiles with `_py_abc` and
  `_statistics`.

- Compile Python dataclasses and class patterns, including keyword-only fields,
  frozen instances and positional matching. Support generic classes and functions,
  lazy type aliases, and runtime inspection through `typing` and `types`.
  Add `enum.Enum` lookup, iteration, aliases and automatic values. Format
  nested containers and records with `pprint`.

- Add Python `array` storage for all 14 pinned type codes, including Unicode,
  signed and unsigned 64-bit values, byte swapping and binary streams. Keep
  aliases intact across in-place array operations and support slice deletion.

- Implement Python `cmath` functions, constants and numeric conversions.
  Preserve signed zero across complex branch cuts, division and text output.
  Exercise complex functions and exact fractions against CPython 3.13.

- Add Python `fractions.Fraction` with exact rational arithmetic, numeric
  conversions, denominator limits, rounding and formatting. Honor reflected
  comparisons and numeric methods when working with Python objects.

- Support single-inheritance Python abstract classes, class decorators and
  virtual subclass registration. Invalidate cached subclass checks after
  registration and apply updated abstract methods to new instances. Build
  the `numbers` hierarchy with the same `ABCMeta` machinery.

- Export Python `errno` constants from the compiler’s C library and preserve
  the CPython 3.13 alias order in `errorcode`. Keep exception argument tuples
  on failed dictionary lookups and format missing keys with their Python repr.

- Preserve optional and readonly members through generic TypeScript returns.
  Check union declarations, nested assertions and indexed reads and writes
  against each alternative. Keep explicit `any` assignments dynamic and
  absorb numeric enum literals into `number` unions.

- Expose Python 3.13 `token` constants, operator mappings and predicates.
  Convert Windows paths and file URLs with `nturl2path`, preserving drive
  letters, UNC paths, escaped separators and invalid path errors.

- Track TypeScript assignments across loop exits, infer paired accessors
  and generic spreads, and check weak types, callback variance, enum keys
  and readonly projections. Accept locale objects and readonly locale lists
  in number, bigint, date and string operations.

- Support Python `quopri` byte and stream conversions, including header
  quoting, soft line breaks and malformed escapes. Split byte strings on
  CR, LF and CRLF with optional line endings.

- Preserve TypeScript array and tuple positions in structural assignments
  and calls. Track skipped `var` initializers and loop entry assignments,
  check method parameter variance and resolve overloads with outer generics.

- Support Python `reprlib` limits, indentation, custom formatters and recursive
  representations. Preserve Python module names, wildcard imports and export
  lists for `colorsys`, `fnmatch`, `keyword` and `textwrap`.

- Check TypeScript getter exits, duplicate signatures, binding defaults and
  unknown catch variables. Narrow unlisted properties after `in` guards,
  resolve bigint and Intl number overloads, and recover diagnostic locations
  for invalid decorators, super calls, yield expressions and JSDoc types.

- Parse Python `getopt` and `gnu_getopt` options, including long option
  prefixes, grouped flags and `GetoptError` details. Support wildcard
  imports and `__all__` for getopt, graphlib, copy and copyreg.

- Export destructured TypeScript namespace bindings, preserve nested tuple
  defaults and ambient rest types, and diagnose excess object keys and
  instance access to static class members.

- Implement Python `graphlib.TopologicalSorter` with ordered ready batches,
  lazy traversal, cycle paths and continued processing of independent nodes.

- Check TypeScript protected member origins and static type parameter scope.
  Evaluate computed accessor names independently and check class references
  in those names. Preserve regular expression delimiters during Unicode
  escape recovery and report reversed ranges at the first endpoint.

- Pass Python exception classes to context managers. Support generator-based
  managers, closing, null contexts, selective exception group suppression
  and synchronous and asynchronous exit stacks in `contextlib`.

- Check TypeScript assignments against the declaring class and preserve
  read-only fields across unions and intersections. Resolve private members
  inherited through interfaces and diagnose conflicting field declarations.

- Register Python copy reducers and extension codes through `copyreg`. Restore
  state, sequence items and mapping entries from custom reduction methods,
  preserving cycles in deep copies.

- Resolve TypeScript class bases from constructor values, preserve inherited
  signatures and mixin members, and diagnose circular generic inheritance
  before expanding type arguments.

- Support Python `copy.copy`, `copy.deepcopy` and `copy.replace` on containers
  and user classes, preserving shared references, cycles and custom hooks.

- Infer TypeScript array elements from indexed writes, `push` and `unshift`
  across branches and loops. Report unresolved element types on reads and
  resolve literal bracket calls through the array method signatures.

- Diagnose premature TypeScript reads and writes, unresolved shorthand names,
  circular type queries and recursive return inference. Preserve deferred
  closure access and annotated recursion.

- Refresh measured TypeScript diagnostics from 281 to 256 mismatches with no
  new failures, retaining all 3,195 first-result comparisons and 16 declarations.

- Refresh Raylib coverage with 597 of 619 public APIs passing across ZX and
  native execution, including 84 browser comparisons. Keep 22 APIs untested.

- Pack and unpack half-precision floats with the Python `struct` format `e`.
  Use the same byte-order and rounding code as NumPy.

- Compare 564 of 605 tracked NumPy names across seven execution paths.
  Allow more time to compile the native comparison program and keep the
  two-minute limit for running it.

- Paint inline text backgrounds in the native renderer so terminal selections,
  colored cells and block cursors remain visible.

- Update a single row of styled text in the native renderer when xterm confirms
  a change. Reuse the mounted controls and preserve normal layout on resize.

- Redraw distant changes separately on preserved software-rendered LÖVE windows
  so moving sprites can leave the background between them untouched.

- Check implicit TypeScript symbol conversions in additions and template
  substitutions. Validate computed accessor keys and index expressions, and
  preserve the value type of symbol-keyed getters.

- Preserve Python annotations on modules, classes and functions. Support
  postponed annotations and `__future__` feature metadata, builtin generic
  aliases and union type checks. Evaluate method defaults once per class.

- Split Python library bindings into 27 public SDK packages. Share C99 matrix
  solvers, statistics, random streams, calendar arithmetic, byte codecs, regular
  expressions and color conversions with other Ziran callers. Keep Python imports
  unchanged and track the new source paths in coverage reports.

- Refresh TypeScript coverage with 2,021 passing cases across all 1,966 tracked
  features, retaining the separate measured diagnostic mismatch count.

- Check absent optional properties and bare returns as `undefined` where allowed.
  Preserve parameter types for methods on objects returned from callbacks.

- Highlight terminal selections as they change, select words and lines with
  repeated clicks, and support asynchronous text clipboard access on the web.

- Update the C99 terminal module to patch changed cells on uniform rows,
  including a moving cursor, and avoid rescanning unchanged terminal output.

- Remove application submodules. Build independent owner checkouts beside Ziran,
  keep product plans with their apps and retire completed implementation plans.

- Infer tuple positions and object defaults for TypeScript binding parameters.
  Check tuple rest arguments at calls and report invalid rest targets in both
  declarations and assignments.

- Preserve generic `Pick<T, K>` indexed reads and filtered `keyof` projections.
  Check optional numeric properties against numeric index signatures and parse
  adjacent closing angles and equals signs in TypeScript declarations.

- Infer TypeScript private field and method types, preserve contextual default
  parameters, and check calls through compatible generic unions. Allow primitive
  arguments and results for empty structural types in generated ZX signatures.

- Match CPython random streams for numeric, text and binary seeds, restore
  generator state and sample from the host entropy source with `SystemRandom`.
  Add distribution sampling, weighted statistics, normal models and nine
  density kernels. Compare all 73 pinned `random` and `statistics` names.

- Document the Windows UI milestone, from a portable ZX03 image to a native
  executable, with host boundaries and on-device acceptance checks.

- Implement live chained lookups, mutable collection wrappers, ordered mapping
  operations and lazy stable heap merging. Check all 77 pinned `collections`,
  `heapq` and `bisect` names against CPython, including key projections.

- Support `String.prototype.substr` and `fixed` on ZX and web, including
  UTF-16 slicing and method references. Improve TypeScript overload diagnostics,
  contextual arguments and private method access through `any` receivers.

- Share SHA-512 block processing between the crypto provider and portable C99
  callers. Expose one-shot byte hashing for reproducible Python random seeds.

- Link coverage cards to language specifications and library API manuals.
  Identify Python modules by name and link grouped modules to their own docs.

- Add POSIX file operations, pure Windows paths, directory walks, globbing and
  file URI conversion. Compare all 138 pinned `pathlib` and `posixpath` names
  with CPython, including open files across replacement and filesystem errors.

- Infer TypeScript generic arguments from repeated parameters, including
  nullable values and object literals with different fields. Parse `this` as
  a type keyword when a qualified name would be invalid.

- Preserve TypeScript method receivers through unions and assertions, select
  overloads by receiver type, and retain recursive callable interface results.
  Validate intrinsic type aliases against their compiler-provided signatures.

- Link coverage cards to their versioned references, label the C99 card and
  its WG14 N1256 specification, and move report and example actions below
  the results.

- Preserve open streams across portable hard links, resolve symbolic links
  relative to their parent directory and expose file identity, permissions and
  timestamps to Python file and path operations.

- Add `argparse` help formatting, option groups, defaults, typed options and
  intermixed parsing. Compare all 36 pinned names with CPython in six languages.

- Add independent `itertools.tee` readers, function and method dispatch,
  decorator metadata, cached properties and ordering helpers. Compare all 34
  pinned `itertools` and `functools` names with CPython.

- Add regular expression scanners, capture metadata and cache control, and
  support ISO week dates, time zone conversion, date limits and fold values.
  Compare all 58 pinned `re` and 99 `datetime` names with CPython.

- Support compiled Python Tk widget methods and window management. Compare
  Tkinter behavior on ZX and native Linux with CPython.

- Add offset writes and repeated records to `struct`, Base32hex, three Base85
  alphabets and streaming Base64. Compare all 37 pinned names with CPython.

- Reduce keyboard latency in native views by dispatching queued key presses in
  bounded batches before the next frame. Native and web `onKeyDown` handlers
  can set `event.refresh = false` when consuming input with no visual change.

- Parse internal XML entities and in-memory DTD and parsed entity inputs on the
  native DOM host. Compare all 85 pinned grammar productions with Chromium and
  Expat across six frontends.

- Round C99 float stores to the nearest binary32 value, including subnormal
  values. Resolve halfway cases using the even significand.

- Infer TypeScript generic arguments through index signatures and intersections.
  Preserve callable overload order and distinguish the result of an empty array
  assignment from the type of the variable it updates. Infer method results
  through chained type parameter constraints.

- Resolve TypeScript instance fields and their `typeof` annotations in the
  class definition’s scope. Keep parameter properties bound to constructor
  arguments and suggest missing receivers for unqualified member names.

- Add Python `shlex.split`, `shlex.quote` and `shlex.join` for shell words.
  Compare sequences and rank similar strings with `difflib.SequenceMatcher`
  and `difflib.get_close_matches`.

- Add Python `_string` format field iterators and `_json` string encoding and
  scanning. Report scan errors at Unicode character positions. Escape lone
  surrogates in Python string representations.

- Support Python `input()` on command-line hosts and `open()` on the portable
  in-memory filesystem. Compare text and binary file operations and scripted
  standard input with CPython.

- Add portable Python colorsys conversions, filename glob matching and text
  wrapping, with runnable examples in all six supported languages.

- Add pinned JSON and XML grammar inventories and popular C99 library comparisons
  to coverage in C, Java, TypeScript, JavaScript, Lua and Python. Keep untested
  public names visible in the inventory totals and searchable detail pages.
- Add raylib directory operations, animated GIF frames, Perlin noise and cubemap
  layouts, backed by portable C99 file and directory state and a reusable raster
  GIF decoder. Support TrueType glyphs, font atlases and C header export,
  normalized touch gestures, offscreen stereo rendering and shader location
  queries for the default software material. Play sounds, two-block PCM streams
  and WAV music through the shared native and browser audio service. Decode
  8-, 16-, 24- and 32-bit PCM WAV files and preserve IEEE float samples on export.
  Compare raylib resource cleanup against the pinned library by tracking released
  allocations and the lifetime of textures and framebuffer attachments. Check
  sound, music and stream volume, pitch and pan against the upstream mixer.
  Report elapsed WAV music time modulo track length after seeking.
  Fill raylib audio streams with callbacks and process converted stereo samples
  in attachment order. Compare the samples before and after processor removal.
  Run a subset of GLSL 330 fragment shaders in the software renderer. Compare
  texture sampling, uniform arrays, color matrices and shader cleanup with
  raylib 6.2. Present software frames in Linux windows and browser canvases,
  receive keyboard and pointer events and retain explicit offscreen builds.
  Compare window geometry, cursor changes and presented pixels on a private
  X11 display and in packaged Chromium applications. Restore keyboard focus
  on Linux, support multiple window icons and compare icon replacement,
  custom exit keys, cursor shapes and pointer crossings with the same reference.
  Receive ordered file drops on Linux and browser canvases. Compare path list
  ownership and release against raylib using Xdnd and browser file events.
  Track window manager events and restore X11 client positions after fullscreen.
  Support minimize, maximize, restore, fullscreen and borderless desktop modes
  on browser canvases. Check the transitions against raylib on private displays.
  Open web links from raylib and verify the URL received by a local HTTP server.

- Add portable Direct2D drawing into WIC bitmaps and DirectWrite text formats
  for C99 programs. Compare the ZX, JavaScript and native results with recorded
  Windows observations in the Direct2D coverage report.

- Use ZX03 for every ZX image, including embedded native programs. Rebuild older images from source.

- Add `ziran server` to compile web projects on localhost and reload browsers on save.

- Support `droppedFiles()` in web apps. Browser providers can retrieve each dropped
  file once through `host.takeDroppedFile(path)` without exposing local file paths.

- Keep the prompt visible in windowed Studio and fit managed terminal panes
  on Linux and the web when the window changes size.

- Read changed xterm rows in a single pass and skip named-key lookups for
  ordinary text. Use SSE2 on x86-64 for long JSON strings while preserving
  portable C behavior for other targets.

- Compile larger web functions with independent branches, including terminal text
  processing, by limiting actual nesting depth instead of counting every jump.

- Expand portable C99 raylib drawing, images, text, files and automation on ZX.
  Add raygui controls and publish separate upstream comparison reports.
- Measure Linux syscall dispatch across all three x86 ABIs and exercise
  quotas, swap, asynchronous I/O and more operations in the diskless guest.

- Keep only the newest pending Windows check for pushes to master and build
  two Windows tools at a time. Reuse one private Wine session per test run.

- Add portable raylib C99 geometry, colors, text and CPU images. Compare
  their behavior against the public raylib 6.2 API on the coverage page.

- Link Python imports to portable C99 libraries. Add exception inheritance,
  async iterator builtins, integer-seeded MT19937 sequences, in-memory Pillow
  pixels, YAML loading, CSV reading, checksums and compression.

- Run headless ZX programs on Linux i386 and x32 and report Linux syscall
  behavior separately for all three x86 ABIs.

- Compile an experimental Python 3.13 subset to ZX and compare saved images
  and native programs with CPython in the Python syntax coverage report.

- Resolve pinned Android integer and string constants in Java. Measure 24,080
  passing fields against the full 99,518-entry API inventory and publish the
  individual reference, ZX, native and portable results.
- Keep Lua scalar caches separate from traced function properties, preventing
  double frees when Java and TypeScript closures carry property objects.

- Show distinct character previews side by side on Android. Keep the selected
  appearance steady while saving and adjust layout spacing with density.
- Report real download progress in Habits and Diary and retain the download
  position when sync is rate limited. Swipe between diary days.

- Keep optional callbacks safe when a guide step has no action. Include ZX
  function locations in Android error reports.

- Expose Linux syscalls to C99 and ZX with explicit byte-buffer and pointer-field
  arguments, lossless integer results and an ABI query. Measure real kernel
  behavior in interpreted and native builds and publish Linux coverage evidence.

- Paint live web images directly and reuse Android image bounds between scene
  changes. Keep practice clocks running while configuring and switching tabs.
- Improve Breeze practice controls, character previews, profile spacing, guide
  placement and input sizing. Download available narration in the chosen language.

- Await async arrow return types before checking their annotations, infer
  callbacks from iterable contexts and retain index signatures in intersections.

- Recover duplicate class declarations in separate checking scopes and report
  conflicts through nested namespace reopenings without losing field errors.

- Distribute conditional types across unions with isolated inference scopes,
  preserve single-member enum assignment rules and export inferred function
  properties. Report static index conflicts at their modifier tokens.

- Refine TypeScript constructor defaults, conditional inference, array interface
  extensions, static index signatures and short-circuit assignment flow. Preserve
  dynamic export types and normalize numeric literal spellings.

- Cache string hashes for indexed object properties and update ordinary fields
  in one lookup. Reuse Android gauge paints, counter metrics and tick geometry
  between animation frames.

- Share object spread and rest field rules in a dedicated compiler unit. Exclude
  private members, read setter-only fields correctly, defer checks on overwritten
  initializers and reject incompatible generic rest arguments.

- Refine TypeScript generic assignment flow, type guards, boolean switches,
  conditional object spreads and global object types. Share member lookup and
  spelling suggestions in a dedicated compiler unit.

- Draw live images in a separate Android view so animation frames reuse the
  surrounding controls in paint order. Limit redraws to the image bounds for
  a single untransformed image, including the breathing gauge.

- Dismiss modal backdrops on release so a cancelled back gesture cannot also activate the screen underneath.

- Group compatibility coverage into languages, frameworks, libraries, web standards
  and platform APIs. Keep C99 module inventories separate and clarify Android API scopes.

- Report TypeScript class heritage, constructor, super call and for-in errors at their original tokens and recover additional diagnostics.

- Draw animated radial gauges and their counters directly on Android Canvas
  without rebuilding the screen or uploading a bitmap per frame.
- Expose Android accessibility service status to apps that provide live updates.
- Let apps expose a contextual action in Android picture-in-picture controls.

- Graph benchmark distributions and statistical comparisons, show explicit ZX
  speedups and slowdowns, and select measured Wine results for Windows.

- Convert LÖVE canvas readback through the image API before checking every
  RGBA8 byte. Re-measure all 24 workloads on Linux, Android, Web and Wine.

- Measure full Shovey gameplay with fresh profiles, validated solutions, raw
  frame timings, startup and peak process memory. Keep unavailable references
  explicit in the separate games and apps benchmark view.

- Resolve source-relative Lua imports in the full-game LÖVE benchmark package,
  including delayed callbacks, and refresh the five-run gameplay measurements.

- Link the Windows clipboard host in native LÖVE executables, sharing the
  provider selection with DLL builds while keeping console programs independent.

- Select benchmark type, platform and runtime comparison with compact dropdowns.
  Inspect raw-sample median, mean, p95, range and standard deviation in expandable
  rows, with a separate view for full games and apps.

- Diagnose reserved TypeScript type names, invalid index signature modifiers,
  constructor type parameters and invalid destructuring defaults. Respect line
  breaks after `type`, `namespace` and `module` when parsing declarations.
- Enforce TypeScript visibility rules for class members, constructors and
  parameter properties. Inherited static methods and accessors now receive the
  calling class as `this`, including calls through `super`.
- Infer TypeScript `keyof` arguments from receivers and property names. Keep
  the connection between a generic key and its value in `T[K]` when checking
  reads, assignments and inferred return types.
- Preserve JavaScript getter and setter pairs when building object literals.
  Check TypeScript accessor signatures consistently in classes, objects and
  interfaces, and report independent errors on duplicate declarations.
- Keep Lua source and package discovery in the build compiler. Web and native
  programs can use the Lua chunk loader without linking compiler filesystem
  functions. Both paths share the Lua parser and ZX emitter.
- Build the compiler and ZX translator as Windows hosts with UTF-8 paths,
  native process and filesystem providers, relocatable DLL packages, and
  repeatable Wine tests using Windows-native GCC.

- Add Windows-host C library compatibility helpers for MinGW-w64 and preserve
  binary contents when opening compiler and package files.

- Let JavaScript catch syntax errors for duplicate and undeclared private
  names, illegal generator defaults and top-level returns in `eval` and
  `Function` source.
- Preserve Script grammar and pinned import fixtures in JavaScript behavior
  and conformance checks. Supply real realms and retain reference errors for
  unresolved cases.
- Reject `await` bindings in JavaScript modules while retaining valid Script
  identifiers.
- Link relative JavaScript dynamic imports with options and trailing commas.
  Evaluate options in order and share live exports and pending top-level
  evaluation across repeated imports.
- Preserve the private names of JavaScript functions and generators in strict
  and non-strict code. Respect shadowed globals, resolve stacked loop labels
  and await resource disposal in blocks and on each loop iteration.
- Check JavaScript `for…in` properties as the loop advances so deleted
  properties are skipped. Inherit restricted function accessors so membership
  checks avoid getters and both reads and writes throw as required.
- Respect line breaks and escaped identifiers when parsing JavaScript async
  arrows and function declarations.
- Validate JavaScript private brand receivers and expose the immutable
  `String.prototype.length` property. Honor array species, inherited indices
  and Proxy reads when flattening arrays and array-like objects.
- Reject `import.meta` and hashbangs in JavaScript function constructor
  parameters and bodies, including async functions and generators.
- Honor replaced JavaScript Object static methods and preserve getter order.
  Reject nullish `Object.getPrototypeOf` arguments and read Error causes from
  every object type, including callable proxies.
- Preserve BigInt results and conversion hooks in JavaScript unary operators.
  Reject synchronous generator reentry and clear its running state after
  each request, including requests that throw.
- Require `new` for JavaScript `Proxy`, honor prototype traps during
  `instanceof`, and enforce property descriptor and deletion rules.
- Preserve the receiver of typed-array indexed writes without coercing values
  written to other objects. Expose shared `Uint8Array.fromHex` and `fromBase64`
  functions that ignore their receiver and return ordinary byte arrays.
- Give the live Kryon Workbook page its own search description, canonical URL,
  sitemap entry and illustrated link preview.
- Show a loading bar until the live Workbook, Kanban and Explorer views open.
- Keep Workbook menus, tools, ranges and sheet tabs readable in light and dark
  themes. Choose a theme under View and add sheets after the last visible tab.
- Add a sheet button and horizontal and vertical scrollbars to Workbook.
  After opening a menu, move across the menu bar to switch dropdowns.
- Recheck array length writability after both numeric conversions. Copying
  array methods validate their result length before reading elements and
  read inherited indices and holes in order on array-like receivers.
- Preserve JavaScript array method identity across reads. Array
  `toLocaleString` calls each element’s method in order and forwards the
  locale and options.
- Read `buffer`, `byteLength`, `byteOffset` and `length` through shared
  TypedArray getters. They check the receiver and reflect buffer resizing
  and detachment.
- Close `Object.fromEntries` iterators when entries fail, preserve the original
  error and create own properties after reading both entry fields.
- Fix JavaScript optional chains through private fields, repeated private
  method initialization and access to `super` before a derived constructor
  initializes `this`. Enforce `super()` in Promise subclasses.
- Support stacked JavaScript decorators on classes, public methods and fields.
  Public `accessor` declarations now use private storage per receiver.
- Check JavaScript private fields on the actual receiver, including proxies.
  Reject writes to private methods and uninitialized fields. Resolve `super`
  calls in default parameters from the method's home object.
- Report the standard names and lengths of Math functions, including the
  two-argument signatures of `Math.min` and `Math.max`.
- Await async generator return values before running `finally`. Forward
  errors during `yield*` and close delegated iterators in the required order.

- Reject null and undefined `Object.hasOwn` receivers before converting the
  property key.

- Convert numeric operands in order before touching the next operand's
  conversion hooks. Throw the standard error objects for BigInt shifts,
  exponents and Symbol comparisons, and coerce BigInt string radices.

- Use each web runtime’s own arrays and `TypeError` objects when settling
  promises. Preserve observable `then` calls and subclass identity through
  `Promise.prototype.finally`.

- Resolve native promises through queued `then` calls so subclass species and
  microtask ordering remain observable. Validate Promise species before
  reading the receiver's `then` property.

- Throw `TypeError` for invalid JavaScript `new` targets after evaluating
  arguments. Preserve getter order and reject `new String(Symbol())`.

- Create own array elements when enumerating property keys and parsing JSON,
  without invoking inherited indexed setters. Throw `TypeError` for null and
  undefined `Object.getOwnPropertySymbols` arguments.

- Require `new` for weak-reference and finalization constructors. Validate
  weak targets and cleanup callbacks before reading `newTarget.prototype`.

- Turn C byte ranges into ZX strings and C value storage into ZX arrays in one
  bulk step. `zxv_string_from_utf8(bytes, count)` and `zxv_array_from(values,
  count)` lower to shared memory instructions instead of per-unit loops, so
  decoding 32 KiB of UTF-8 takes microseconds instead of tens of milliseconds;
  `zxv_string` keeps its NUL-terminated form and malformed UTF-8 becomes
  U+FFFD in every path.

- Native provider builds and ZX images of the same C module now share one
  decoder: the bulk value entries are declared against the runner's decoder
  instead of carrying a second copy of UTF-8 decoding in the portable header,
  and a provider build without them fails to link by name.

### TypeScript

- Distinguish duplicate fields from method overloads, infer class indexes from
  computed keys, and check branch and loop conditions at their source positions.
  Keep enum declarations together when they form a single branch or loop body.
- Distinguish missing and inaccessible private names. Check duplicates,
  method writes and setter-only reads while keeping private storage lexical.
- Recover at malformed object keys and variable declarations, and reject
  reserved `await` bindings in async functions.
- Check generator defaults, class fields, delegated iterables and async
  return values. Preserve contextual types and report errors at their source.
- Preserve public function and method overloads, validate their implementations
  and modifiers, and recover independent parameter and generator diagnostics.
- Capture generic arguments in returned functions and class methods, including
  recursive applications, contextual defaults and private member identity.
- Check tuple and object rest bindings, iterator protocols and trailing void
  parameters with the same types used by ordinary assignments and calls.
- Report malformed numbers, Unicode escapes and unterminated strings at their
  source positions. Recover at argument and parameter boundaries to report
  multiple syntax errors in one compile.
- Preserve recursive generic arguments, merged interfaces and constructor
  overloads. Check abstract constructors, methods and accessor declarations.
- Track tuple positions through indexing and mapped types, fold enum
  constants, and diagnose invalid operator operands and assignment targets.
- Recover from missing expressions and overload implementations so later
  declarations retain their own diagnostics and computed-name bindings.
- Preserve alternatives through TypeScript object spreads and check constructor
  returns, initialization order and global `Symbol` redeclarations.
- Diagnose strict TypeScript identifiers and misplaced parameter modifiers
  while continuing to check the rest of each declaration.
- Report TypeScript errors in source order with UTF-16 columns. Distinguish
  syntax errors from type errors, check switch cases across unions, and
  identify missing fields and malformed index signatures.
- Distinguish symbol keys from string and numeric indexes in TypeScript.
  Check inherited index signatures, computed method names and accessor pairs,
  and report independent errors at the affected declarations.
- Check both operands of `instanceof`, preserve constrained generic types in
  matching branches and call custom `Symbol.hasInstance` methods with their
  receiver. Report circular constraints through unions and resolve
  `typeof undefined` consistently with the global value.
- Support `instanceof` for TypeScript classes and their subclasses. Instances
  now pass the check inside constructors and static initializers, and a plain
  object with matching fields fails it. The checker narrows unions in both
  branches and preserves the type arguments of matching generic instances.

- Report independent name, argument and signature errors in one compiler run.
  Point to the missing member or first extra argument and keep checking later
  statements. Resolve forward references in generic parameter constraints.
- Point assignment errors at the target and preserve the array receiver in
  optional calls such as `groups.get(key)?.join(",")`.

### HTML

- Keep navigation handlers connected to their promises, resolve dynamic
  `data:` imports through the document loader and accept a leading `super()`
  call in derived web host constructors such as audio worklet processors.

### CSS

- Resolve `font-size-adjust: from-font` from the selected font’s x-height,
  cap height or zero width. Children inherit the computed ratio even when
  they use a different font.

## [0.11.0] - 2026-12-13

### Highlights

- Compile an experimental subset of Java directly to ZX. Try [Petal Catch](https://ziran-lang.org/docs/libgdx) with the shared math and libGDX bindings. Running the game requires no JVM.
- Use Java array initializers, enhanced loops, switch expressions, numeric casts, text blocks and simple generic classes. The [Java guide](https://ziran-lang.org/docs/java) explains the supported forms of overloading, boxing, lambdas and class checks.
- Translate a saved ZX image into C with the standalone `zx2c` tool. Java, TypeScript, JavaScript, Lua and C programs share the ZX execution model.
- Explore separate [Java](https://ziran-lang.org/coverage/java) and [libGDX](https://ziran-lang.org/coverage/libgdx) reports. The [coverage page](https://ziran-lang.org/coverage) links to individual failures, identifies overlapping TypeScript checks and shows SDK and platform results.
- See multiple TypeScript errors in one run, including uninitialized fields, implicit parameter types and reads before assignment. Material controls expose consistent accessible names, and CSS scale factors accept percentages and reject lengths.

### All changes

- Spread TypeScript generators in array literals and calls, such as
  `[...g()]` and `Math.max(...g())`, on the native and browser runtimes.
  They expose `next()` without an iterator method, which `for...of` already
  accepted.

- Reject null bases before converting computed assignment keys and reuse the
  converted key for the write. Convert computed binding and class keys without
  reading inherited property descriptor fields.

- Use the same capitalization for visible and accessible Material buttons and
  tabs. Accept percentages in CSS scale transforms and reject length units in
  scale factors and matrix coefficients.

- Report the correct names and lengths for the four URI encoding and decoding
  functions on portable web. Using `new` with any of them now throws a
  `TypeError` on all runners. Link `AsyncFunction` and its prototype to the
  guest realm’s `Function` and `Function.prototype`.

- Expose a shared `Date.prototype.toTemporalInstant` method on the portable
  runner. Validate buffer lengths and maximum lengths before reading a
  `Reflect.construct` receiver's prototype.

- Compile TypeScript classes that extend `Error`, `TypeError` and the other
  standard error constructors. The class constructs the native error, passes
  it the `super()` arguments and adds its own fields and methods, so
  `instanceof Error`, `message` and `cause` behave as in JavaScript.

- Keep Windows runners linked against msvcrt.dll working when they format or
  parse a fractional number. That runtime has no per-thread locale, and
  `print(5 / 2)` exited with `cannot select thread numeric locale`; it now
  switches the process numeric locale only when it is not already `C`.

- Decode C strings with `zxv_string` in linear time. Text built at run time
  was appended one character at a time, so a module returning 200 kB took
  seconds and a 2 MB read took minutes; `tests/zxv/run.sh` checks a 1 MB
  input.

- Compile the OQS ML-DSA-44 and ML-KEM-768 algorithms from pinned portable C
  to ZX for native and browser use. Preserve the existing Mesh wire interface.

- Report source diagnostics for JavaScript early errors: function and class
  declarations in single-statement bodies, strict reserved words, labelled
  and unlabelled break or continue targets, top-level return, import.meta as
  a for-of target, duplicate exports, class fields named constructor, BigInt
  and numeric-separator literals, and directive prologues with non-simple
  parameters.

- Preserve ordinary own properties and accessor receivers on collections and
  typed arrays when sealing or freezing them. Keep typed-array indices separate
  from named properties and reject non-extensibility for resizable-buffer views.

- Require `new` for JavaScript `Promise` construction and check the executor
  before reading `newTarget.prototype`. Preserve the receiver of static
  Promise methods, including when a method is detached or called indirectly.
  Support deleting Promise properties, expose callback names and lengths in
  the correct order, and recognize `Promise.any` errors in the web runtime.
  Let command-line programs exit when only unscheduled Promise handlers remain.

- Read array-like arguments in order for `Reflect.apply`, `Reflect.construct`
  and `Function.prototype.apply`. Validate constructors before reading the list
  and use ordinary arrays for non-constructor `Array.of` and `Array.from` receivers.

- Keep `keyof` names in inferred records, preserve iterable element types and
  avoid adding `undefined` to optional reads of required values. Merge repeated
  primitive types when indexing large tables. Honor derived methods on typed
  arrays so a Buffer can supply its own encoding and slicing behavior.

- Keep all reusable modules in the public Ziran organization. Update the libGDX,
  React and WASM-4 repository links and publish libGDX packages as `ziran/gdx`.

- Throw `ReferenceError` when a JavaScript closure reads or writes a lexical
  binding before initialization. Track each destructured name separately and
  preserve the bindings captured by earlier loop iterations.

- Close active iterators when JavaScript destructuring fails and preserve the
  original error if cleanup also fails. Resume generators at yielded targets
  and defaults, and reject destructuring assignments to constants.

- Preserve computed keys, accessors and method receivers when generators
  yield inside object literals. Copy spread properties in key order before
  later yields, without calling inherited setters.

- Evaluate JavaScript class keys once, preserve getter and setter order, and
  use the actual receiver for inherited static accessors. Validate the base
  class before computing member names and follow the prototype chain for
  built-in subclasses, including promises and generator functions.

- Infer the results of Promise callbacks, including asynchronous returns and
  error recovery. Check spread arguments to `push`, `unshift` and `splice`
  against the array element type.

- Share `DisposableStack` and `AsyncDisposableStack` methods on their prototypes.
  Validate receivers, honor subclass construction and await async cleanup in
  reverse registration order, preserving each error when several callbacks fail.

- Share Object prototype methods without binding them to the object that reads
  them. Preserve explicit receivers, inherited accessor definitions and proxy
  prototype traps, and keep the web Object prototype's prototype immutable.

- Speed up Material renders by keeping attribute checks in ZX, shortening
  missing prop reads and emitting direct web calls for `typeof`, `Array.isArray`
  and `Object.keys` when their targets are known.

- Check logical assignments against their targets and keep the value from
  either branch. Track initialization of local variables across conditional
  writes and cleanup in `finally`.

- Expose POSIX `join` in `ziran/process/path` and update Autotrade to use it.

- Observe inherited indexed accessors during array mutations, including changes
  to length writability and freezing. Define `Array.of` results and `arguments`
  indices without calling inherited setters.

- Preserve string search coercion and symbol-hook order, reject regular
  expressions in `startsWith`, `endsWith` and `includes`, and compare canonically
  equivalent Unicode strings equally.

- Expose branded buffer and DataView prototype methods and accessors. Recheck
  view bounds after buffer resizing and preserve method identity on the web.

- Materialize configurable function signatures once so deleted `name` and
  `length` properties stay deleted. Snapshot bound signatures and keep portable
  closure arity outside guest properties.

- License Ziran under BSD-3-Clause and include license files in ZX module packages.

- Resolve same-package Java classes on demand and call imported base
  constructors. Explain the shared ZX build path and standalone `zx2c` in
  the SDK quick start.

- Include the libGDX inventory and both ZX clients in the combined coverage
  report and searchable framework results. Track the game replay separately.

- Resolve explicit Java source imports by package, bind module interfaces
  during type checking and report errors at the original Java tokens.

- Add Petal Catch with Java game logic, TSX controls and portable libGDX
  lifecycle, input, viewport and sprite bindings. Compare the game simulation
  with upstream and provide optional sound and music controls.

- Compile an experimental Java source subset to ZX. Java and TypeScript
  clients now run the same libGDX reference cases without adding a Java
  runtime to Ziran applications.

- Add portable libGDX vector and rectangle bindings using the shared math
  module. `npm run coverage:libgdx` compares them with libGDX 1.14.2 and
  reports the rest of the core API as untested.

- Coerce `String.prototype.lastIndexOf` search values and positions in order,
  and reject construction of string and array prototype methods.

- Dispatch borrowed array sorts directly and consume collection constructor
  iterators incrementally, closing them on errors while preserving the original
  exception. Keep web closure metadata independent of guest WeakMap overrides.

- Translate a saved ZX image to C with `zx2c`, including standard input and
  paired native metadata for embedding. The compiler and standalone tool share
  the same emitter and native startup code.

- Resolve recursive class fields and retain individual element types in nested
  destructuring assignments. Keep namespace interface members separate when
  merging repeated declarations so type checking terminates.

- Check generic constraints against complete unions. Report missing method and
  constructor implementations, uninitialized fields before later abstract methods,
  and empty element access in constructor and optional chains.

- Match Temporal offset syntax, relative-date limits and year-month duration
  validation on the portable web runner while preserving field coercion order.

- Reserve the exception argument in catch closures even when an empty
  destructuring pattern declares no bindings, so their ZX images load correctly.

- Paint CSS rotations, skews and fractional scales on native boxes, borders,
  text and images. X11 and Android now follow the transformed edges for
  rendering and pointer input, and repaint the moved bounds.

- Recognize nested JavaScript destructuring defaults, keep `using` names
  uninitialized while evaluating a `for-of` iterable, and stop reading
  regular expression flags at Unicode whitespace.

- Close JavaScript iterators when helper argument validation fails, preserving
  the original error. Reject reentry while closing a helper after its first
  yield and reject construction of `Iterator.from`.

- Support scoped `i`, `m` and `s` modifiers in JavaScript regular expressions
  on web and native targets. Respect Unicode word boundaries, reject invalid
  constructor escapes and recognize `RegExp` subclasses with `instanceof`.

- Diagnose invalid JavaScript and TypeScript regular expression literals
  during compilation, including malformed Unicode properties, named captures,
  backreferences, class set expressions and quantifiers. Syntax errors in
  constant `eval` and `Function` strings can be caught at the call site.

- Fix a native crash during garbage collection after a function or method
  call with spread arguments, including startup of Three scenes.

- Validate Temporal options, calendar fields, ISO annotations and range limits
  with typed errors. Preserve exact duration totals and relative-date arithmetic,
  and require construction with `new` in JavaScript and typed sources.

- Reduce standalone web downloads with compact ZX string and instruction
  records. Share generated call and array helpers and omit the numeric compiler
  from fixed web views with no eligible functions. Both loaders accept compact
  records. Ordinary ZX output keeps its original encoding.

- Schedule promise timers in headless, native and web programs through
  `ziran/process/timers-promises`. Expose the Lucide `Clock3` icon with
  its two CSS classes in `ziran/icons/lucide-react`.

- Read and write gzip buffers with `ziran/zip/zlib`. Check all concatenated
  members against one output limit. Await optional promises and unions
  consistently in inferred and checked code.

- Read from open file handles and write to descriptors at a specified offset
  or the current position. The process module also exposes `fsyncSync`,
  `closeSync` and `statfsSync` for durable writes and disk space queries.

- Export recursive class instance types and resolve types through namespace
  imports. Preserve the result type of each position in `Promise.all` and
  `Promise.allSettled` for array literals and fixed tuples.

- Add streaming UTF-8 `TextDecoder` and `TextEncoder` to `ziran/bytes`.
  Buffer slices share their original bytes and retain typed array methods.
  C99 modules can inspect prototypes and throw `TypeError` and `RangeError`.

- Carry request-local values through async functions, promise handlers and
  timers on native and web runners. The process module now exposes
  `AsyncLocalStorage.run` and `getStore`. Resolving a promise with a typed
  array or Buffer no longer fails when it has no `then` property.

- Fix web builds that compile the native module without async support by
  keeping references to Promise helpers out of those builds.

- Match more of the pinned TypeScript upstream corpus: enum, namespace,
  class and interface declaration merging, ambient function overload
  chains, labelled statements, `for...in` and `for...of` header errors,
  strict-mode reserved bindings, enum member widening, index-signature
  coexistence and the upstream TS2391, TS7010 and TS1160 diagnostics.

- Spread any iterable in array literals and calls, as in `[...new Set(items)]`
  and `Math.max(...values.keys())`; values without an iterator throw a
  `TypeError`. `Set` methods such as `union` and `isSubsetOf` accept set-like
  objects with `size`, `has` and `keys`, validating `size` as JavaScript does.

- Reject invalid regular expression modifiers such as `(?s-s:a)` and `(?-:a)`,
  and lone or incomplete quantifier braces like `/a{1,/u` in Unicode mode,
  with a `SyntaxError` as JavaScript requires.

- Throw `TypeError` for `new` on built-in functions that are not
  constructors, such as promise resolving functions and iterator helper
  methods, and for `Reflect` calls whose target is a symbol.

- Apply CSS transforms (`translate`, `rotate`, `scale` with
  `transform-origin`) and basic-shape clips (`border-radius` with
  `overflow: hidden`, `clip-path: circle()`) in the native renderer, with
  matching hit testing, damage tracking and Android clipping.

- Queue async generator requests: `next`, `return` and `throw` calls made
  while an earlier request is still running wait for it to settle, so two
  quick `next()` calls receive consecutive results instead of the same one.

- Adopt thenables when resolving promises, as JavaScript requires: an object
  with a callable `then` settles the promise through a later job, a throwing
  `then` getter rejects it, and each resolve/reject pair ignores calls after
  the first. Resolving a promise with itself rejects with a `TypeError`.

- Deliver body and window event handlers, live `children` and `childNodes`
  collections, `cloneNode`, `MutationObserver`, fetch responses with headers,
  abort signals and WebSocket in the native HTML runtime, so the behavior
  coverage suite matches Chromium on every measurable case.

- Let a browser-hosted element receive keys pressed anywhere in the document
  through `onDocumentKeyDown`, after element handlers, as Material UI's
  snackbar uses to close on Escape. Material UI also follows the upstream
  keyboard behavior of tabs, menus and autocomplete.

- Report computed CSS values the way browsers do in the native HTML runtime:
  quoted URLs, `rgb()` colors including `currentColor`, pixel lengths for
  `em`, line widths and transform origins, completed positions and counters,
  normalized path data, opacity numbers and 2D transforms as `matrix()`.
  Shorthands such as `list-style`, `border-image`, `mask` and `offset` list
  their initial values. Honor `all` resets and `timeline-trigger` names in
  the cascade, and serialize text emphasis, text box trimming and text size
  adjustment in computed styles.

- Keep the default value of a plain `<textarea>` in the browser host. Patching
  its absent children no longer clears the text. React views convert
  `style={{...}}` objects to CSS, and Material UI matches more components.

- Lead the Material UI gallery with its live showcase and run every example
  on its category page. Previews use the module's dark palette, the
  JavaScript showcase loads its stylesheet and the category icons show again.
  Material buttons accept `color="inherit"`, and disabled text and icon
  buttons stay transparent.

- Parse `import.source(specifier)` in JavaScript and run `import('')` when
  the code reaches it. A JavaScript module has no source representation, so
  `import.source` evaluates its specifier and returns a promise that rejects
  with `SyntaxError`. An empty specifier names no module, so that import
  rejects when it runs instead of stopping the build.

- React views built with `createRoot(App)` remount the children of a keyed
  `Fragment`, render elements made with `createElement(Component, ...)`, give
  text `onChange` handlers an event with `event.target.value` after each edit,
  and give `onSubmit` handlers an event with `preventDefault`. A view library
  opts in by exporting a `JSXFormEvent` type.

- Report JavaScript reference errors when the code runs. A name that is not
  declared anywhere throws `ReferenceError` when it is read or assigned
  instead of stopping the build. A `let`, `const` or parameter used before its
  declaration has run throws `ReferenceError`, and assigning to a `const`
  throws `TypeError`. TypeScript sources are unchanged.

- Call Android Java providers such as HTTP from async functions. Async code
  runs on its own stack, and Android's runtime rejected Java calls made there
  with a stack overflow, so every request failed before it was sent.

- Use WebSockets on Android. The `ziran/websocket` module adds a Java provider
  with the same messages, binary frames and closing handshake as Linux and
  browsers.

- Add a JavaScript source to every live example. The framework pages and the
  Material UI and CUI galleries show and run a `.jsx` or `.js` entry next to
  TypeScript, Lua and C. A `.jsx` file compiles as JavaScript.

- Accept computed keys in destructuring patterns, such as
  `const { [name]: value, ...rest } = record`, in declarations, parameters and
  assignments. The key is converted once and left out of a rest element.
- Construct classes and factories that JavaScript imports from TypeScript or
  C modules, by name or through `import * as`, the way typed code does.

- Declare further methods on `Uint8Array` or another array type with an
  interface that extends it. C99 modules create byte arrays with
  `zxv_new_bytes` and attach such methods with `zxv_set_prototype`.

- Read JavaScript array patterns through the iterator of the value, so sets,
  maps, generators and other iterables destructure like arrays. A pattern that
  ends before its source calls the iterator's `return` method.

- Return an exit status from the command-line runner after a program and its
  pending work finish. C99 modules can define accessor properties with
  `zxv_define_property`.

- Keep BigInt results of arithmetic in collected frame slots in native
  executables. A collection between two operations could free an intermediate
  BigInt that the generated code still held in a C variable.

- Accept `Float32Array`, `Uint32Array` and the other real-valued typed arrays
  in Three element `args` and numeric properties, as react-three-fiber does
  for `bufferAttribute`. C providers create and read typed arrays with
  `zx_numeric_array` and `zx_numeric_elements`, so vertex buffers reach the
  renderer without one boxed number per component.

- Name anonymous JavaScript functions, arrows, methods and classes after the
  variable, parameter, property or destructuring default they initialize. An
  anonymous class now reports an empty name. An empty object pattern rejects
  `null` and `undefined`.

- Score behavior separately from inventory coverage at `/coverage/behavior`.
  It runs every eligible Test262 and TypeScript conformance file with full
  diagnostic positions, compares computed CSS values, HTML event handlers and
  Web APIs with Chromium, and records screen reader output, rendered pixels,
  compiler profiles and one checkout workflow on Linux, Chromium and Android.
  React and Material UI cases cover lifecycle, keyboard and overlay behavior,
  and multi-component applications compare their accessibility trees. SDK
  checks run SQLite, files, HTTP, WebSocket, audio and data modules on the ZX
  interpreter, native executables, Chromium and an Android device.

- Build native WebSocket providers against a libcurl that supports the `ws`
  scheme. A Nix curl without it made every native connection fail.
  Coverage counts open their individual cases and show changes since the
  previous published run.

- Continue an awaited value into the binary operators that follow it, as in
  `if (await hash(path) !== expected)`. Accept object types with several
  members in an arrow function's return type, and resolve a class named in
  `import type` from a module loaded only for its types.

- Keep a variable's declared type after a guarded assignment from a function
  in another module. With `let book: Workbook | null`, assigning inside
  `if (!book)` and then calling a method reported TS2349, which stopped Kryon
  Workbook from compiling.

- Throw `TypeError` and `RangeError` objects for built-in runtime failures such
  as reading a property of `null`, calling a value that is not a function or
  passing an invalid count, radix or length. JavaScript `catch` blocks and
  `instanceof` checks previously received plain strings. Object spread now
  skips `null` and `undefined` and copies string indices.

- Create a pending promise in a C99 module with `zxv_promise_with_resolvers()`
  and settle it later from a bound callback.

- Add the `ziran/tray` module: a status icon with a menu in the desktop
  notification area, activations that wake the UI loop, and hiding the window
  to the icon. Linux uses StatusNotifierItem and dbusmenu; Android reports no
  tray.
- Map names that existing code uses without importing them to package
  exports with a `[globals]` table in `ziran.toml`. `ziran update` records the
  table in the lock, and each project source that uses a name receives it.

- Choose between overloaded call signatures by the argument types as well as
  their count, and declare the same method several times in an interface, as
  in `on("data", listener)` and `on("end", listener)`. Generic calls infer
  type arguments from a callback's parameters and through generic aliases, so
  a typed `promisify` keeps the wrapped function's arguments and result.

- Import a namespace's exported types together with the namespace, split a
  string by a regular expression, and keep the declared object type after
  assigning an object to a variable that could also be `undefined`.

- Publish all text and terminal entries from C99. Generate editor declarations
  with `npm run bindings` and check them with `npm run bindings:check`.
  Reuse unchanged xterm rows and Marked blocks, share Unicode 15.1 widths
  and measure edit latency, memory and throughput with `npm run bench:modules`.
  The benchmark also times bulk terminal output and Markdown parsing, runs as ZX
  images and native executables, compares each result with xterm.js and Marked,
  and can build on one machine and measure on another.

- Judge Test262 files that V8 cannot complete on the pinned JavaScriptCore and
  then on engine262, so JavaScript coverage no longer leaves them unresolved.
  Count a file that completes without reaching an assertion when the reference
  and all three Ziran backends agree.

- Use a class imported by name as a type as well as a value. A value import
  now also brings the type exported under the same name from that module.

- Use `<zx.h>` to pass numbers, strings and callbacks directly from C99. The
  framework examples and both UI galleries use `Value`, `zx_call` and
  `zx_bind` with positional event arguments.

- Reuse unchanged virtual list rows when returning to a screen and update
  their styles after a reorder. Skip redundant layout of fixed-height flex
  columns when the child’s size is independent of its content.

- Run xterm.js and Marked examples from Coverage in C, TypeScript and Lua.
  The terminal reuses the libvterm engine. Inspect individual case results for
  each frontend and run the selected language across both UI galleries.

- Compare all 422 named exports of Three.js r180 with the C `three` module on
  the ZX interpreter and as native code. The module adds generated geometry,
  lines, points, instanced and skinned meshes, helpers, loaders, keyframe
  playback, a renderer that draws through the native canvas, and audio objects
  that drive a host-supplied audio graph.

- Draw lines, points, sprites and instanced meshes in the native 3D renderer.
  Use the `threeLine`, `lineSegments`, `lineLoop`, `points`, `sprite` and
  `instancedMesh` elements with `lineBasicMaterial`, `pointsMaterial` and
  `spriteMaterial`, or the Three constructors `Line`, `LineLoop`,
  `LineSegments`, `Points`, `Sprite`, `InstancedMesh` and `BatchedMesh`. All
  thirteen Three helpers are drawn the same way.

- Draw bound Three skeletons, dashed lines and textured points. Pointer events
  follow posed triangles, line strokes and point squares. Clicks pass through
  the gaps between dashes.

- Pass C99 functions such as `void reverse(void)` and `void update(double dt)`
  directly to ZX modules with `zxv_callback`. Use `zxv_bind` for captured state.

- Highlight code by language in the website guides and live examples, including
  the C99, Lua and TypeScript tabs and the editable Material UI theme.

- Leave the DOM renderer out of native React view bindings. Keep the React
  focus and imperative handle examples typed when refs start empty.

- Reuse the frame’s text storage for SVG attributes and inline styles,
  including numeric dimensions, when native views refresh.

- Preserve optional callback signatures after lazy initialization across
  conditional branches.

- Open live framework examples from Coverage and inspect evidence separately.
  Run the Three.js, React, LÖVE, Material UI and CUI demos in C, TypeScript
  or Lua. LÖVE callbacks share the C executor in web builds for all three.

- Share native code for common calls, closures and local assignments in
  size-optimized builds.

- Check generic arrow functions, keep inferred record fields and map entries
  typed, and narrow values initialized inside a guard. Math functions that take
  a variable number of arguments now accept spread iterables.

- Preserve array and collection types across optional chains, reductions and
  module exports. Decode JSX character references once and support DOM tags
  selected at render time, browser sockets and canvas gradients.

- Type object-shaped generic arguments and utility types, narrow filtered arrays,
  and run `for await...of` with iterator cleanup. Client type queries can refer
  to server declarations without loading their implementation.

- Reuse native UI strings and render only the distinct parts of rounded shadows.
  Prepare saved Practice cards after the local profile loads on Android.

- Map exact project imports to locked SDK entries, load literal dynamic imports
  on demand and install pinned Git sources offline from the package checkout.

- Use the same navigation across the Ziran website, including Coverage, Modules
  and Benchmarks. Choose light, dark or system colors in the top right.

- Try the interactive Material UI showcase at `/mui`. Compare the same TSX
  on production React DOM and Ziran in 30 browser workloads with raw samples,
  per-run medians, 95th percentiles and download sizes at `/benchmarks?compare=mui`.

- Compare Ziran .zx and native C across eight CUI workloads at
  `/benchmarks?compare=cui`. Download raw timings and matching frame hashes,
  or run `npm run bench:cui` on Linux.

- Minify the web host and fetch the ZX image while the entry script loads.
  Compile synchronous UI callbacks with shared local bindings and defer
  calendar initialization until an application uses Temporal. Standalone
  views omit the dynamic compiler and calendar library when unused.

- Resolve exact `node:` imports from project mappings and verify source-pinned
  host providers. The process SDK now exposes POSIX path operations, the home
  directory and the host name through portable entries.

- Cache packaged carousel artwork at the display size on X11 so revisiting
  a page can reuse its decoded image within the existing memory budget.

- Skip a second native style pass on unrelated branches when a structural
  selector requires a direct parent with a specific class. Reuse the Breeze
  navigation buttons when switching between screens.

- Switch between TSX, Lua and C on every CUI and Material UI example. Copy
  or download the selected language and keep it selected across both galleries.

- Use the same SDK modules from TSX, Lua and C. C supports static imports,
  direct ZX calls and object and array constructors. Lua and C can now start
  UI applications and load stylesheets directly.

- Open the official CUI documentation from the reference links. Label coverage
  as Ziran binding functions and link each function to its live example.

- Reuse native styles and inherited variables outside the reach of `:has()`
  selectors. Skip inactive transitions and look up only the event handlers
  a control can use when rebuilding a screen.

- Preserve JavaScript receiver and constructor identity for borrowed methods,
  numeric views and cross-realm construction. Apply object conversions before
  validating resizable buffer accesses and honor custom slice constructors.

- Open each standards suite, independent conformance results and measurement
  details on separate pages under `/coverage/`. Old bookmarks still work.

- Reuse measured sizes when returning to a native list and verify the new
  layout before painting. This avoids a second render on unchanged Habits visits.
- Update Terminal selections by row, drag through scrollback and toggle the
  menubar. Explorer now queues icons by visible range and edits paths inline.
  Rill reuses window frames while moving them.
- Benchmark Kryon apps and Rill on isolated displays. Skip redundant Workbook
  grid redraws and index Kanban filters and module catalog searches.

- Load prepared native libraries directly from the SDK. Start X11 graphics
  alongside controller and font discovery, and overlap browser audio device
  discovery with WebAssembly loading. Batch new glyphs and compile the array
  shader on first use. Lua builds now emit only the ZX image.

- Prepare LÖVE libraries with `make native-host`. The first `zx run` or
  `ziran run` can then use them with an empty user cache. `make preview-host`
  optimizes the shared WebAssembly runtime for faster editor previews.
  With an empty cache, Play reads the prepared SDK directly. Browser-only
  changes rebuild JavaScript and reuse the matching WebAssembly runtime.

- Speed up the first native launch by compiling provider sources in parallel.
  Reuse unchanged C objects when rebuilding the runner and its libraries.
  Scan the Nix store once per native command.

- Run the current project with `ziran .`. Reuse the browser host across
  matching VS Code previews. `make preview-host` prepares the LÖVE host
  before the first game opens. New VS Code previews can copy the prepared
  runtime directly without starting Node to rewrite the same files.

- Install `ziran` and `zx` with `make install-cli`. Run a project directory
  directly and create `ziran.toml` from its entry file on first use.

- Link circular JavaScript imports and compile computed local `import()` URLs
  into website images. Share live module namespaces across importers. Decode
  the linked ZX instructions during web export to shorten browser startup.
- Preserve `this` in JavaScript method calls, including computed and optional
  calls. Media query listeners now receive changes on the correct object.
- Measure JavaScript separately on the coverage page with a pinned Test262
  sample run through the ZX interpreter, native code and portable web runtime.
- Run the hosted Taiji shell in ZX Terminal and open ZX Explorer in the same
  filesystem. Install the desktop launcher from `apps/taiji` with `make install`.
- Use the ZX linker for browser scripts. Preserve top-level JavaScript
  declaration rules and failed module imports across scripts. Keep ordinary
  HTML attributes such as `once` separate from event handlers.
- Render packaged HTML stylesheets, web fonts and images in the native X11
  viewer. Honor responsive widths, automatic margins and image aspect ratios.
- Explore all 12 CUI functions at `/cui` with live previews and downloadable
  TSX. Adjust a waveform or record samples in the interactive playground.
- Browse Material UI at `/mui` with a dedicated page for each of 129 components.
  Try 52 live examples and copy their TSX. Customize the color, corner radius,
  density and appearance in the theme editor and download the resulting CSS.
- Compile linked and inline JavaScript and HTML event handlers to ZX modules.
  Run them in the web runtime with browser script ordering, shared document
  globals and lazy imports. Rebuild existing website images from HTML.
- Route X11 input method events to their own windows so apps receive
  keyboard input when IBus is running.
- Start Terminal in Home by default. Restore saved tabs only when requested
  and honor folders opened from Explorer.
- Customize mode, colors, text size, contrast and motion in Entity profiles.
  Position Breeze navigation at the top or bottom. Correct reversed column
  layout and keep the same Practice lighting and lunar phases with reduced
  motion, without shipping duplicate images.
- Reuse preloaded carousel artwork on single slides and with reduced motion
  enabled, without enabling a horizontal drag or displaying extra controls.
- Keep Practice swipes and counts inside the selected category, hide the
  pager for single practices and remember each tab's last selection.
- Publish Android text edits with their caret in one update, preserve keyboard
  composition and avoid reconfiguring unchanged editor layouts. Reuse Markdown
  lines and Diary photo lists, and keep the editor open on sync acknowledgements.
- Compile immutable ASCII arrays passed to the portable UTF-8 decoder as ZX
  strings, avoiding repeated decoding of static artwork during navigation.
- Prepare shared PNG and WebP icon sheets off the Android UI thread within
  a separate memory budget. After Android reclaims carousel previews, warm
  them again when returning to the carousel.
- Group the original Tai Chi recordings' Ogg headers and packet lengths for
  better APK compression. Preserve all languages and both voices offline.
- Let Android carousels prepare packaged artwork for direct tab jumps. Practice
  uses this for the first visit to each category. Cache large cropped layers
  as textures on accelerated Android 9 and newer displays.
- Trim transparent margins from large Android carousel layers before caching
  and uploading them. Preserve source coordinates and filtered edges so more
  pages can be reused without decoding the artwork again.
- Let Android discard unused codec functions and data when linking audio apps.
  Keep the fast and best-quality resamplers used for streams and decoded clips.
- Paint the interiors of rounded boxes in spans and sample full-width vertical
  gradients once per scanline. Keep antialiasing at the edges.
- Avoid building fixed-height list rows twice when their snapshots depend on
  measured bounds. Use ZX strings directly for shared icon lookups.
- Restore incoming Android carousel artwork before caching the pages leaving
  the screen, so rapid category changes keep the next image available.
- Keep recently displayed carousel artwork on the X11 display when switching
  screens. Reuse up to 16 MiB of packaged images and discard unused previews
  and live frames when their pages unmount.
- Reuse decoded artwork when returning to Android carousel pages. Give
  previously displayed images priority over neighbouring previews within
  the existing cache limit. Draw the destination of Android Back during
  input handling, just as for a tap.
- Reduce the native code packaged in Android apps. Share common property and
  variable access code, build record keys directly in their destination and
  avoid copying contiguous values twice when creating records, arrays or closures.
- Avoid restyling the whole screen on a press when sibling and `:has()`
  selectors only watch other states. On Android, drop page previews first
  under moderate memory pressure so the last visible page can reopen quickly.
- Speed up Practice banners by reusing cloud samples and skipping the still
  image beneath opaque artwork. Keep the original reduced-motion images.
- Prepare small packaged WebP icon sheets on Android's image worker after
  the first frame. Keep a separate pixel budget for these sheets so opening
  the app launcher can reuse decoded profile artwork.
- Reuse computed styles across repeated rows in native ZX apps. Check earlier
  siblings only where a CSS selector can match them, and keep exact positions
  for rules that use `:nth-*`.
- Speed up navigation in native ZX apps by parsing CSS declarations once per
  stylesheet, indexing rules that depend on pointer state and retaining cached
  styles across unrelated focus changes. Avoid a duplicate Android layout when
  a tap has already drawn the destination with the finger lifted.
- Prepare small packaged icons after the first Android frame and draw rounded
  images without a separate path clip. Reuse text measurements across tabs
  and pages, and release unused icon previews under memory pressure.
- Use the smaller Android OpenSSL build for apps that display sealed images
  and only need the supported cryptographic operations, including Breeze.
- Center Practice Settings on wide screens and give each breathing preset
  its own row on phones and desktops. Keep the category tabs visible when
  returning from a scrolled Practice screen in Breeze.
- Reduce work when switching screens in native ZX apps. Index UI fields,
  speed up common record and native function lookups, and collect temporary
  objects on quiet frames when the heap approaches its allocation limit.
- Reuse decoded Android carousel previews when returning to Practice. Release
  the previews under memory pressure. Size SVG layout buffers to each icon and
  reuse small paths when drawing the same icons across screens.
- Route Android Back through the active Habits screen in Breeze, including
  the Shop when no control has focus. Reduce direct ARM64 Breeze APK size
  while retaining all offline recordings and artwork.
- Avoid an extra layout on Android tab changes and redundant CSS work on
  light-themed screens. Reuse Breeze navigation icons and the Practice alert,
  create preference controls when Settings opens, and reduce temporary objects
  when building portable UI components.
- Save the selected Practice card once per swipe within a category. Remember
  each category’s last card when leaving it, including after an app restart.
- Route taps through the target’s parents and reuse measured positions during
  scrolling. On Android, poll idle screens less often and reuse the background
  when scrolling a dialog. Share the heap check code in compact ARM64 builds.
- Save Android settings with a fully synchronized write-ahead log. Avoid
  rewriting unchanged values when switching pages or practices.
- Stop the Habits overview and Shop in Inner Breeze from redrawing continuously
  when the language stays the same.
- Stop Android service notifications from spinning the UI thread while the
  screen is off. Poll pending work when the window becomes visible again.
- Open large Diary journals faster and skip redundant account and Practice
  refreshes while scrolling in Inner Breeze.
- Keep keyboard shortcuts working in the active Explorer pane after a rename,
  location change or cancelled dialog.
- Reuse the visible dialog when scrolling on a touchscreen. Limit style updates
  to the elements affected by a press, including in selectors that use `:not()`.
- Open the Habits Shop with offline account data. Use the plus and pencil to
  manage rewards in dialogs, with prices and purchase buttons on the right.
- Show achievements by app in Profile and practice history in linked habits.
  Play breathing cues on Android and keep the live count visible in picture-in-picture.
- Speed up Terminal output, Find and Copy by keeping plain scrollback lines
  as text with their original colors and links. Keep input responsive and
  drain queued output before reporting that the shell has exited.
- Export linked HTML pages, scripts, styles and media from a single ZX image.
  Keep browser metadata and no-script content intact. Use intrinsic image
  dimensions and responsive CSS in web views, and let compiled scripts use
  DOM collections, browser constructors and asynchronous navigation.
- Speed up bursts of plain text in Terminal by scrolling whole lines together
  in the portable ZX engine. The Linux provider no longer ships a second screen
  implementation.
- Size positioned percentage widths against their containing block so animated
  layers stay aligned with their artwork when the left edge is inset.
- Install the ZX builds of Explorer and Terminal as Linux desktop commands.
  Explorer opens your home folder and accepts a directory from the launcher.
- Copy numeric arrays into 32-bit ZX views in one pass during scrollback.

- Reuse short native property names between collections and resolve Material
  tab labels, selection and keyboard focus once per render.
- Allocate small object literals, including JSX props, with their keys and
  values in one block to reduce allocation work during screen changes.
- Open the public ID QR code on the first username tap in Diary. Read current
  values when a hidden view first appears on native and web screens.
- Open signed-in Diary offline and save edits on the device before the first
  download. Keep both texts when that download finds an entry for the same day.
- Recognize assignments on every continuing branch of `if` and `try` statements
  when checking TypeScript variables declared without an initializer.

- Keep carousel slides on screen while swiping. Reuse the painted strip and
  prepare nearby images before the next gesture on Android and X11.
- Show the original Markdown for the line being edited. Restore its formatting
  when focus moves away, and place the caret at the tapped position.

- Compile JavaScript modules with dynamic parameter types. Iterate generators
  lazily, run cleanup on loop breaks and evaluate destructuring defaults in
  their lexical scope. Match TypeScript diagnostics for tuple bounds, readonly
  assignments, generic constraints, abstract members and merged interfaces.
- Support capture substitutions in regular expression replacements and throw
  `SyntaxError` for malformed JSON and `RangeError` for BigInt division by zero.

- Support function-scoped `var` declarations, including hoisting, repeated
  declarations and shared loop bindings. Report type conflicts and reads of
  unassigned variables in the declaring function.

- Use Temporal without a browser window. ZX and native programs support ISO
  dates, times, durations and nanosecond instants in UTC and fixed offsets.

- Select file ranges with Shift in Explorer, use Ctrl to select separate items,
  and press F4 to open Terminal in the selected folder. Keep keyboard navigation
  working after opening an empty folder with a double-click.
- Scroll long lines faster in Terminal. Keep accents attached at the right
  margin and avoid freezes when repeating a zero-width character.
- Run terminal emulation, history, selection and Find in portable ZX. Build a
  shell with `TerminalView` and a Linux PTY, or replay the same VT data in a
  browser without a local shell.
- Browse large folders in pages, watch for changes and move files to Trash
  from portable ZX applications. Linux applications can exchange file lists
  with desktop file managers and open documents in a selected application.
- Keep native dialogs with SVG controls working when a C widget constructs
  them at runtime. Expanding a window no longer repeats its previous contents.

- Use independent ML-DSA-44 account and device signatures in Mesh. Keep
  ML-KEM-768 collection key envelopes and separate installation keys for
  older Inbe and Breeze clients through December 12, 2027 UTC. Keep Ed25519
  and X25519 in the SDK for compatibility with older clients.

- Expose CUI widgets to assistive technology, support multiline text entry and
  track the public CUI binding in the coverage report. Defer browser updates
  triggered by blur until the current view finishes rendering.

- Expand TypeScript support for generic calls, classes, generators, function
  receivers, disposal stacks, tagged templates and sparse arrays. Compile
  literal `eval` and `Function` source into standalone programs.

- Parse typed CSS feature queries and apply cascade, media, container and scope
  rules. Expand native HTML support for browsing contexts, reflection, storage,
  navigation, DOM events, canvas drawing, media, object URLs and form data.

- Expand portable C99 support for complex arithmetic, variadic calls, wide
  characters, formatted streams, in-memory files, numeric conversions,
  calendar functions and nonlocal jumps.

- Browse the module inventory at `/modules` and filter by category,
  implementation status and search text. Compare quantum resistance, key
  sizes and recommended parameters in the Cryptography category.

- Compile eligible numeric ZX call graphs into WebAssembly in the browser.
  Pack integer-only C statics into typed arrays and simplify conditions and
  byte access across ZX targets. Speed up drawing lines with visible endpoints.

- Remove unused C static initializers and share identical C helper bodies in
  linked apps. Pack large integer tables instead of emitting each assignment.
- Apply the measured Android viewport before the first draw and reuse recorded
  drawing commands while scrolling on Android 9.

- Compile synchronous ZX arithmetic and drawing loops into browser JavaScript.
  Use exact integer multiplication in C images and speed up the WASM-4 module’s
  lines, shapes, sprites and bitmap text.

- Let Escape dismiss the topmost native dialog, dropdown or popover before
  a focused control or the page can act on the same key.

- Speed up integer and escaped string output in ZX JSON snapshots. Fold identical
  native code in compact Android builds and use Thumb-2 on ARMv7.

- Compare `.zx` with LÖVE, React Native and WASM-4 in separate benchmark tabs.
  Build WASM-4 style C cartridges for ZX and try the Star Drift example.

- Let C providers process counted runs of numeric method calls. LÖVE uses
  this for transforms, curve sampling, PCM data, image rows, drawing and
  event queues. Process fixed-width binary records in blocks and combine
  adjacent pixel-aligned canvas tiles with the same tint into strips.

- Reduce native ZX redraw and text layout work. Store smaller UI nodes, reuse
  single-line layouts, and size X11 text metrics and paint buffers to the scene.
  Refresh changed text decorations and CSS borders during partial redraws.

- Apply independent Lua pixel channel transforms in bulk, speed up byte string
  conversions and avoid heap scratch space for common Bézier curves.

- Batch exact integer reductions and dense table fills in the ZX interpreter.
  Lua debug hooks and operations with metamethods retain normal dispatch.

- Exercise 1,502 of 1,786 CSS features, including every property in Webref
  8.8.2. Check selector and declaration support, media conditions and the
  cascade for nesting, layers, registered properties and containers.

- Speed up Base64, LZ4 and deflate data processing, stream SHA-2 blocks, and
  reduce copying when ZX programs sort numbers or join Lua byte strings.

- Share native element metadata across layout, accessibility and the ZX runner.
  Skip absent properties, avoid temporary tag strings and compute CSS sibling
  positions in linear time. Check visibility once per ancestor chain.

- Compare stock LÖVE and ZX on the Benchmarks page with downloadable timings
  for 24 workloads. Load encoded FileData directly with `love.image.newImageData`
  and import the shared LÖVE API from TypeScript.

- Release browser view listeners, styles, pending frames and observers when
  a ZX session ends or a launch fails. Avoid observing static views.

- Match browser UI siblings in order and index only reordered lists. Skip
  unchanged DOM writes and share editing listeners across each mounted view.

- Remove unused code, strings and resources when linking applications across
  ZX modules. Libraries built with `--external-packages` can share the host's
  package implementations.
- Reuse native scroll geometry during captured pans, cache X11 box painting
  and reduce Android text measurement and drawing work.

- Link each standards coverage card to its pinned reference. Add cases for
  every C99, HTML and TypeScript inventory entry and 426 CSS properties.
  Report failures separately from the number of features exercised.

- Grow web interpreter locals and closure storage as they are used. Release
  the original local reference once its value moves into a captured cell.

- Write Lua string operations and multiple results directly into their final
  buffers. Avoid temporary keys for registry and metamethod lookups. Keep
  `unpack` results alive when a lookup triggers collection.

- Share buffer growth across arrays, records, Lua tables and the browser
  bridge. Keep record keys and values together and reuse storage on updates.

- Trace deep ZX object graphs without recursive calls or a separate work
  buffer. Keep Lua weak-table tracking local to each collection.

- Validate ZX images at load time in the browser and keep unused functions
  packed until first use. Decode long UTF-16 strings in bulk.

- Reduce ZX allocations for closures, UTF-8 strings, array spreads and maps.
  Reuse argument storage across Lua calls, spread calls and frame callbacks.

- Expand the LÖVE 11.5 runtime with shaders and layered drawing, Theora video,
  bitmap fonts, audio effects and recording, controller input, channels, binary
  data and ZIP mounts. Share the underlying codecs, mixer and host utilities
  across packages and exercise both Linux and browser builds.

- Give browser input and rendering time during long async loops. Resolve nested
  promises without recursion and reuse the browser's math dispatch table.

- Build `libzx.a` for custom hosts with `make runner-portable`. Share error
  recovery between regular and async calls, trace coroutines without global
  hooks, and release promises with multiple listeners after settlement.

- Schedule async view work in bounded batches on desktop and Android. Keep
  idle windows asleep and reuse the VM stack for frame callbacks.

- Decode browser strings in batches and identify provider requirements during
  image validation. Derive the browser instruction table from the C definitions.

- Reuse stacks within an async batch, release completed task and coroutine
  stacks promptly, and keep suspended values alive across garbage collection.

- Open ZX apps and libraries in reusable Linux, browser and Android runners.
  Call exports from the console on Linux and Windows. Map images while loading,
  defer optional providers and combine browser updates before each paint.

- Draw LÖVE particle systems, apply transforms and channel masks, and query
  renderer limits and font metrics. Add standalone physics shapes with ray and
  mass queries, PCM sound data, WAV decoding and static audio source metadata.

- Simulate LÖVE worlds with bodies, fixtures, contacts and eleven joint types.
  Edit indexed meshes, draw sprite batches and retained text, rasterize glyphs,
  use stencil and depth tests, and import or export controller mappings.

- Allow native ZX providers to build preprocessed assembly alongside C on Linux
  and Android without passing C declarations to the assembler.

- Inspect language-agnostic ZX module identities, C source origins and native
  bindings independently of frontend interface IDs and declaration signatures.

- Read compressed 2D KTX images with LÖVE. Query the available texture formats
  and upload supported mip chains on native and browser graphics hosts.

- Run the Namespace filesystem provider in the browser. Apps can read bundled
  assets and commands can work in a persistent IndexedDB directory.

- Rebuild only affected compiler sources. Reuse the preview web host across
  app edits, check its inputs and outputs before each reuse, and return module
  metadata during compilation so the editor can skip a separate inspection.

- Support LÖVE `File` and `FileData` on native and web hosts. Preserve binary
  data, file positions and write buffers, reuse filtered metadata tables, and
  keep browser saves on the same mounted filesystem across identity changes.

- Install single-image packages directly under the owner, such as
  `modules/ziran/audio.zx`. Run `ziran install` to refresh an older layout.
  Multi-image packages keep their directories.
- Preserve package paths when linking single-image packages so entries with
  the same source filename in different packages stay distinct.

- Run the Kanban CLI in a browser and keep its working directory in IndexedDB
  across page loads. ZX commands can receive arguments and environment values
  and report output and status without requiring child processes.

- Add `ziran inspect IMAGE.zx --details` for section offsets, export slots,
  compiled function records and resource sizes. The VS Code ZX editor links
  these records to their bytes and can edit and save the image.

- Inspect event declarations on HTML elements and show which ones target the
  window. Read typed properties from parsed HTML, including table spans,
  inherited translation, form defaults and keyboard tab order.

- Run Mesh URL validation, normalization, HTTP and WebSocket path joins, and
  Entity origin checks in ZX without loading native Mesh code.

- Compile the file picker client and its request protocol to ZX. Use the same
  Files package in Audio and ZIP, and clean up Windows workspace files while
  a reader still has them open.

- Decode AVIF resources explicitly in the browser and use the returned RGBA
  image in views and 3D textures on Linux and the web. Include the renderer
  when a portable C component creates the Three canvas.

- Preserve HTML doctype identifiers and handle escaped script text, head
  `noscript`, and initial `selectedcontent` in native documents. Exercise every
  indexed HTML element and check implicit submission across all input states.

- Expose the LÖVE frame loop and event handlers on native and browser hosts.
  Read back RGBA8 canvases, update image regions, and restore drawing targets
  after errors. Verify blending and texture sampling with rendered pixels.

- Compile document storage, account scoping, glTF inspection and the HTTP and
  Paint clients into portable ZX. Browser C services can now bundle data files
  such as Paint’s story font alongside their rendering code.

- Update browser previews from unsaved editor buffers. Apply Lua entry edits
  in the running game and replace compatible ZX images in the open page,
  preserving focus and matching scalar signals in mounted views. Skip native
  library discovery for ZX and browser builds.

- Compile ZIP parsing, DEFLATE, CRC and entry verification into portable ZX.
  Keep file reads and atomic writes behind the filesystem host. In-memory
  archives now run in the browser without WebAssembly or zlib.

- Install only compiled ZX images in app modules folders; keep declarations and
  platform build inputs in the managed project cache. Preserve those inputs
  through clean, cache unchanged browser hosts, and bundle browser adapters into
  the app script instead of publishing one JavaScript file per runtime module.

- Sign and import protected single-module Mesh release-v2 packets from
  signed builds using the app's release ledger and publisher pin. Keep signed
  releases for older loaders in the app's update history.

- Validate the complete LÖVE 11.5 keyboard vocabulary and track held keys by
  physical scancode without exhausting a lifetime key table. Reconcile stale
  keyboard reference entries against the pinned official runtime, retaining
  explicit exclusion reasons and adding previously missing constants.

- Restore compiler execute permissions during builds even when its timestamps are
  current. Include the root module index in ZX inspection for entry diagnostics.

- Implement LÖVE Transform and BézierCurve objects through shared portable math
  algorithms, plus global random-state restoration with atomic validation. Add
  passing native and browser evidence for all 52 pinned math API entries.

- Measure LÖVE API cases on both native Linux and the browser C/Wasm host.
  Implement smooth and rough line rendering and preserve line style in graphics
  state, with unsupported API entries still visible in the coverage inventory.

- Find Emscripten in `~/emsdk/upstream/emscripten/emcc` when it is absent from
  PATH, honoring explicit `EMCC` settings. Preserve web build errors and exit
  statuses without a redundant `ziran: node failed`, and clean failed build caches.

- Implement RGBA8 ImageData mapping, clipped/overlapping pastes, cloning and raw
  byte access in the LÖVE bindings; preserve events when refilling a consumed
  queue. Include LÖVE in combined coverage runs and expand its native Lua/C
  evidence from 39 to 105 of 1,680 API entries, retaining observed failures.

- Let browser service providers call compiled ZX functions in the active VM,
  sharing module state without a native binding or duplicated implementation.

- Catch browser runtime errors as message strings, matching native ZX while
  preserving explicitly thrown values.

- Link shared modules once across compiled entries and reject conflicting copies.

- Copy C byte-string initializers through a shared ZX loop and reuse aggregate
  initialization registers, keeping large catalogs practical in native builds.

- Expose shared clock, locale and UI host capabilities to portable C. Preserve event
  payloads and array-map arguments for portable callbacks.

- Preserve rest parameters in packaged function signatures so portable C
  callbacks accept the same arguments across source and compiled imports.

- Compile the Records and Bytes modules into portable ZX and update native
  consumers to their shared C codecs. Add portable C callbacks with captured
  state and argument arrays for stateful module bindings.

- Link shared C data across units and expose ZX arrays, strings, objects and
  functions directly to portable C modules through `ziran_value.h`. Preserve
  tagged values in aligned aggregate and overlapping memory copies.

- Run the math module's numeric implementation directly from portable ZX.
  Add portable C allocation, C-locale character functions and overlapping
  memory moves; fix enum tags, array designators and pointer subtraction.

- Compile C module implementations into one portable ZX image with distinct
  function tables, cross-unit function linking and stored function pointers.
  Lower exact 64-bit arithmetic and fix nested includes, source-ordered macros,
  nested macro arguments and the portable math bindings used by the math core.

- Share native color parsing across declarations and shadows. Convert HWB, Lab,
  LCH, OKLab, OKLCH and predefined RGB/XYZ spaces to native sRGB; premultiply
  alpha in sRGB color mixing and resolve currentColor after the color cascade.

- Report a missing Emscripten compiler before native browser dependencies build,
  including the EMCC and VS Code configuration needed to select it.

- Map logical sizes, spacing and border edges using the final cascaded writing
  mode and text direction. Preserve declaration order against physical properties,
  inherit logical axes, and reject negative padding atomically.

- Share CSS number and identifier tokenization across numeric values and
  declarations. Decode escaped property names, function names and dimension
  units, and exercise native CSS token boundaries and malformed-input recovery.
- Evaluate typed CSS numeric functions in a reusable parser and support
  piecewise `linear()` animation easing, including discontinuities and
  extrapolation. Exercise native numeric, animation and transition behavior
  against the pinned CSS inventory.
- Measure the portable C99 frontend against a pinned C99 TC3 section inventory
  and independent compiler behavior cases across ZX, native and portable JS.
  Refresh Cockpit charts and searchable evidence from measured local reports.
- Execute C source-line metadata and register clearing in the portable JS runtime.
- Implement Lua 5.1 file I/O, package loaders, and debugger operations across
  ZX, native, and portable Wasm. Let Lua serialize and reload ZX functions
  and preserve method names and argument positions in library errors.
- Evaluate native CSS media types, boolean conditions, dimension ranges,
  orientation and aspect ratios. Preserve nested media conditions for rules
  and keyframes across viewport changes.
- Render native HTML progress and meter controls with normalized values and expose
  their values to assistive technology. Honor disabled fieldsets and explicit
  form ownership in native controls.
- Recognize TSX `htmlFor` labels on native controls and add a runnable HTML
  controls preview with current, measured cockpit evidence.
- Inspect native UTF-8 HTML document trees with `ziran inspect-html`. Current
  coverage includes implied structure, character references, raw text, table
  construction and processing instructions.
- Compile the functions selected by `ZIRAN_NATIVE_PROFILE` to native code and
  retain the remaining bytecode in native executables and Android packages.
- Pack Android DEX and native libraries with Deflate level 9 by default.
- Offer opt-in higher APK compression for the app image, DEX and native
  libraries through `ZIRAN_ANDROID_COMPRESSION=maximum`.
- Run pending async tasks before a headless native executable exits.
- Collect UI garbage at allocation thresholds instead of forcing full collections
  during every tree rebuild and Android draw.
- Support element-targeted scrolling for captured drag and press gestures.
- Record Android scenes directly into the hardware canvas instead of rasterizing
  and uploading full-screen bitmaps, and update measured list positions before
  rebuilding a scrolled virtual window.

- Play native Ogg Vorbis music through the shared audio service on Linux and Android.

- Size native buttons from their visual children so multiline share and copy controls remain fully visible.
- Expose a shared press-gesture UI entry and bounded zip byte reads that fail closed on malformed archives.
- Render live RGBA image providers on browser and Android hosts for CUI surfaces.
- Open app assets in browser builds and VS Code previews, including recorded
  narration, through the same resource interface used on native hosts.
- Dismiss the active modal on an outside press while consuming the gesture;
  preserve inside-origin drags, nested focus restoration and live dialog themes.
- Add a runnable account-forms cookbook using shared C fields and one TSX/CSS
  layout for native, browser and Android.
- Support controlled semantic form submission on native, browser and Android hosts,
  preserving textarea newlines, consumed events and disabled default submitters.
- Render direct flex text and viewport CSS lengths on native hosts; preserve
  translucent Android shadows and masking when requesting numeric password input.
- Center dialog titles and use a plain, themed close control.
- Link declared NDK system libraries for Android host providers.
- Correct Lua multiple assignment, mixed table constructors, native tail-call
  frames, empty table removal and assertion messages; restore runtime loading.
- Reduce Android app downloads through optimized native builds, optional scalar
  storage, a smaller SQLite configuration and separate crash symbols.
- Generate Android launcher icons for each display density with `ziran icons`.
- Support optional native function entry profiles for build-size analysis.
- Center single-line field text vertically and honor `text-align` in native
  fields, and keep native focus rings inside the clip of scrolling containers.
- A tap or click that opens a new screen, dialog or popover no longer presses
  or hovers the element that appears under the pointer.
- Native backgrounds accept `rgba()`, and a translucent `dialog::backdrop` now
  dims the content behind a modal dialog on Linux and Android.
- Retain X11 scroll frames and repaint only the changed edge strips where
  eligible, preserving exact text and rounded borders.
