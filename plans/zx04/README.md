# ZX04 implementation and migration plan

**Status — ZX04 is the default SDK image.** Read the [wire contract](image.md)
for rebuilding existing apps and packages. The [LLVM backend](llvm.md) replaces
`zx2c`. The [measured migration](migration.md) tracks execution, image size
and outstanding work. [Adaptive guest execution](adaptive-guest.md) is an
opt-in development mode. Android promotion and performance parity remain open.

## Recommendation

Keep one portable `.zx` application. Optimize the linked program once, before
writing the image. Make the useful results survive a trip through the file.
Run a downloaded image as soon as the host has verified it and granted the
required services. Let established code generators handle machine-specific
work where they beat the existing implementation.

Keep Ziran's language semantics, C99 modules, native UI, host interfaces and
portable execution. **Retire duplicated optimization and machine code paths
one at a time**, with a named replacement and evidence for every deletion.
A faster native backend alone requires no new file version.

```text
C99    TS / TSX    Lua    Python    other supported frontends
                         ↓
        language rules, linking and module initialization order
                         ↓
       shared typed graph → portable optimization → verification
                         ↓
            one deterministic .zx image with resources
                         ↓
           decode and verify → bind allowed host services
                         ↓
    portable executor  |  native JIT  |  packaged AOT  |  web / Wasm
```

The last row shows explicit execution choices for the same program. Packaging
can do the final two steps on the build machine. The app carries no CPU
addresses, native code cache, backend IR or device-specific profiling state.

## What the measurements tell us

The [Shovey evidence from 15 December](https://git.waozi.xyz/ziran/ziran/src/commit/e4dd162132c39314cbe1fd6625b608f2bcaacf07/plans/zx03/acceptance.md#separate-redraw-regions-15-december-2026)
compares the same game on Linux. Times are milliseconds. Rows come from
different experiments and must not be summed.

| Measurement | ZX03 AOT | LÖVE 11.5 with LuaJIT | What to investigate |
| --- | ---: | ---: | --- |
| Rendered launch to exit, seven pairs | 1,430.581 | 2,956.929 | Four pairs reached 2×. Track repeatability. |
| Same runs with each run's move writes subtracted | 1,404.528 | 2,209.054 | The ratio drops from 2.067× to 1.573×. Keep disk costs visible. |
| Unrendered campaign, 176 levels | 669.106 | 459.500 | Isolate core execution from rendering. |
| Move processing, 25,792 actions | 223.551 | 54.312 | Start here. The gap is 169.239 ms. |
| Board setup | 87.724 | 19.377 | Trace byte reads and repeated decoding. |
| Save encoding | 94.763 | 14.973 | Separate transformations, allocations and writes. |
| Winning frame | 89.554 | 56.719 | Attribute input, audio conversion, draw and sync separately. |

The rendered profile counted 514,471 compiled root closure calls and zero
interpreted calls across 427 game and entry bodies, 280 module bodies and 28
harness bodies. Native host work sits outside those counters. **Compiled code
can still pay for dynamic lookups, boxed values and generic calls on every
iteration.** Inspect the emitted loop before attributing the gap to code
generation. Keep game-level reuse of an already decoded board and changes to
audio or redraw regions in separate experiments.

The [pinned cleverWASM results](https://git.waozi.xyz/ziran/ziran/raw/commit/09ebbe9a75a19d18b8a6eb901bd889a11ab7d06d/site/assets/cleverwasm-benchmarks-linux.json)
cover 162 workloads. cleverWASM won all 60 complete comparisons. The geometric
mean of ZX time divided by cleverWASM time was 551.59×. Keep the 102 unpaired
cases visible. The [harness](../../tests/benchmarks/cleverwasm/README.md)
compares warm original Wasm JIT calls against Wasm translated through wasm2c,
C99 and ZX03 AOT. It excludes compilation and startup. That measures the cost
of two complete paths. It cannot predict the gain from changing one backend.

## Milestones and decision points

| Order | Deliverable | Condition for moving forward |
| --- | --- | --- |
| 0 | Frozen workload set and a trace from source through the saved image | Identify the first point where a useful type, operation or binding disappears. |
| 1 | Shared optimizer on the existing format | Demonstrate a reduction in measured work on two consumers with identical results. |
| 2 | Written format decision and, if needed, a minimal ZX04 specification | Both readers enforce every new obligation, with portable execution working first. |
| 3 | Shared execution interface and Android cold launch | Run the same saved bytes in a fresh process with no compiler or native cache required. |
| 4 | Comparison of native backends using the same verified inputs | Select the smallest set that passes correctness, latency and resource requirements. |
| 5 | Adaptive execution on eligible targets | Prove a running app can change compiled entries without losing state or repeating effects. |
| 6 | Migration, removal and final report | Account for every supported consumer and remove each superseded production path. |

### 0. Find the first lost optimization

Freeze the SDK revision and local diff, module locks, app sources, assets,
build flags, toolchains, CPU and device details. Hash the exact image and each
executable. Run timing and profiling separately. Keep raw results outside the
published reports until validated.

Start with a byte scan that calls a small classifier and accumulates a count.
Use a typed C99 module export from both Lua and TypeScript. Include an empty
view, a slice with an offset, the last valid index, an invalid access and a
callback that mutates the storage. Trace the corresponding operations in
Shovey and a second consumer such as the sieve workload.

1. Capture the linked graph, optimized graph, serialized instructions, graph
   read in a fresh process, generated C or machine code and runtime counters.
   Use the existing [inspection commands](../zx03/README.md) and extend them
   only where a boundary is invisible.
2. For every step, record the element type, bounds, callee identity, possible
   writes, allocations, checks, helper calls and source locations. Classify
   each missing fact as never inferred, lost during encoding, recoverable on
   load or ignored by the backend.
3. Compare the original, one change at a time and the combined result.
   A type lost during lowering belongs in the frontend or shared graph. A
   surviving typed load lowered to a generic helper belongs in the backend.
   Only an unrepresentable requirement goes to the format review.

**First deliverable.** Provide an annotated before/after loop, per-iteration counts,
a mutation counterexample and timings from both consumers. If the loop is
already efficient, follow the measured cost to the next operation.

### 1. Optimize once before writing the image

The [ZX03 image](../zx03/image.md) already describes typed blocks, block
parameters, calls and dynamic values. Start at `src/compiler/zx03.c` and trace
what is actually emitted. Reuse the existing single static assignment (SSA)
representation. Keep one definition of each operation's result, traps and
observable effects. Run these passes over linked functions in this order.

1. Resolve immutable imports, signatures and direct calls. Preserve module
   initialization order, replaceable bindings, closures and argument conventions.
2. Infer scalar types, ranges and storage identity. Mark reads, writes,
   allocations, throws, callbacks, suspension and host I/O. Treat an unknown
   call as capable of invalidating every fact it can affect.
3. Inline small proven callees under a size budget. Propagate constants,
   simplify branches and eliminate unused pure operations. Track code growth.
4. Keep values unboxed across compatible calls and loops. Forward repeated
   loads and hoist invariant checks when the range and absence of interfering
   writes are proven. Preserve the first observable exception and its location.
5. Remove temporary allocations only if identity cannot escape. Preserve
   garbage collector roots and write barriers. Verify after every pass in
   diagnostic builds and always verify the final graph.

For the scan, aim for one range check before a nonempty loop, indexed byte
loads and scalar arithmetic. A callback that can resize the buffer invalidates
the proof. Retain the required checks at the correct point. Never specialize
on an app name, a benchmark input or the last observed value.

Keep language rules explicit, including JavaScript coercion and negative zero,
Lua metatables and multiple results, Python integer growth, supported Java
integer behavior and C99 signedness. Check overflow, NaNs, aliasing, exceptions,
reflection, async resumption and debug locations against the existing semantics
of each frontend. Use the same portable operations for equivalent work.

### 2. Migrate the portable image

ZX04 keeps the typed graph and packs each common instruction header into one
word. This saves eight bytes per instruction and requires a new reader. The
[specification](image.md) defines extended counts, invalid encodings and the
reader contract. The [word and view experiments](word-ranges.md) use existing
operation IDs. They require no extra image features.

Rebuild apps and providers from source. Keep the native and browser readers
in agreement on valid images, malformed inputs and unsupported revisions.
Keep the local native ABI separate from portable image framing.

### 3. Start downloaded apps immediately on Android

“Immediate” means **no whole-app compilation on the path to the first usable
screen**. Download, verification, initialization and drawing still take time.
The [portable guest experiment](portable-guest.md) verifies a host-supplied
app ID and digest with `openPinnedEmbeddedFile` on Linux and Android. The
protected child sets `interpreted = 1`. The [adaptive mode](adaptive-guest.md)
uses the same verified child. Its worker compiles hot functions only after
input. The Moto tests distinguish direct provider calls from frames presented
by Inner Breeze.

Use Inner Breeze as the acceptance scenario. Keep host product work in its
own repository and reusable loading work in the SDK and owning module.

1. Download one portable image into app-private staging. Verify the expected
   publisher and digest against trusted metadata, enforce the existing 64 MiB
   limit including resources and reject incomplete transfers. Validate the
   exact bytes that will be opened. A failed update leaves saved data intact.
2. Check the supported format, required imports and host capabilities. Run
   initialization and the `hostedCommand` identity exchange with services
   denied. Reject missing, duplicate, reserved or mismatched identities.
3. Bind only the granted broker operations. Mount `hostedView` using the
   native renderer. Record first draw, first input acknowledged and the first
   completed action. The portable executor is a complete execution mode.
4. Only in an explicitly enabled adaptive mode, schedule bounded background
   compilation after interaction. Cancel work on close, replacement or memory
   pressure. Publish code at a safe boundary. Do not reinitialize the guest.
5. Persist the verified portable image and guest data separately. Reopen
   offline, survive process death, and test interrupted updates and revocation.
   Report the exact failure when a required mode or capability is unavailable.
   Never switch to a different package or execution mode on failure.

**Packaged AOT** compiles a known image ahead of distribution and delivers
matching native code with the Android package. **Downloaded guests** must be
usable without that step. Treat on-device AOT for later launches as a separate
experiment. Measure compilation cost, reuse, battery, disk and invalidation
against JIT and portable execution before adding a persistent native cache.

Review the actual distribution channel against [Google Play policy](https://support.google.com/googleplay/android-developer/answer/16559646?hl=en)
and [Android dynamic code guidance](https://developer.android.com/privacy-and-security/risks/dynamic-code-loading).
Play restricts downloading executable code such as DEX and native libraries.
Its exception for certain VM or interpreter use with indirect Android API
access gives no blanket approval for a custom JIT. Establish eligibility per
channel and device, including executable memory protections, before enabling
native compilation. Never download a replacement native library as a guest.

On a physical ARM64 phone, test cold process with empty code cache, warm
process, offline restart, compilation disabled and each permitted compiled
mode. Include low memory, rotation, background/resume, close during compilation,
a malformed guest, a denied service and an image update. Compare the same
image hash, state, service log and visible output. Record download time
separately from verified open, first frame and first responsive input.

### 4. Choose the smallest proven backend set

Define a C99 boundary around the verified graph and the runtime entry points.
Specify scalar arguments and returns, dynamic values, handles, closure
captures, exceptions, allocation, collector roots, suspension and calls into
the host. Use `src/zx/native_abi.h` to detect local layout mismatches. Keep
target instruction selection, registers, scheduling and relocation after
image verification. A backend must consume the reopened program without
access to source files or private compiler state.

| Candidate | Experiment | Decision it informs |
| --- | --- | --- |
| Historical C baseline | Compile the optimized graph through C with pinned compiler flags. Inspect residual helpers and build time. | How much speed comes from fixing the shared graph alone? |
| [Cranelift](https://cranelift.dev/) | Prototype a narrow C interface to an isolated Rust library. Test direct graph lowering on x86-64 and ARM64, first for hot functions and then AOT. | Can one backend handle both fast compilation and packaged code? |
| [LLVM IR](https://llvm.org/docs/LangRef.html) | Compare direct offline lowering with the existing C route through Clang. Check integer overflow, floating point and pointer assumptions. | Does a separate optimizing AOT path justify its build, size and maintenance cost? |
| [WebAssembly](https://webassembly.github.io/spec/core/) | Exercise the same typed operations in the browser path and compare original Wasm fixtures independently. | Which validation and lowering techniques transfer, and where does translation dominate? |

First cover arithmetic, the byte scan, a typed call and an indirect call with
signature validation. Then add mutation, allocation, an exception, a callback
and a real module. Inspect target code and compare outputs at each step.
Run native C and original Wasm controls separately from the same-graph
comparison. Keep unsupported cases in the denominator. Do not require a
Wasm translation step for native apps.

Keep the core and modules in C99. Record the toolchain, pinned source,
license, attribution, supported targets, package size and update cost of each
external prototype. No new mandatory toolchain follows from the experiment.
Prefer one backend when it satisfies both workloads. Retain the existing
route if the candidates fail the agreed measurements. Record the selection
and rejected alternatives before changing production defaults.

### 5. Specialize only what the running program reveals

Use [LuaJIT's optimization options](https://luajit.org/running.html) as a
reference for load forwarding, loop optimization and allocation sinking.
Apply proven transformations in milestone 1. Reserve runtime specialization
for observations such as table layout, callee identity and actual numeric types.

- Count hot calls and loop back edges. Bound compile time, code bytes and
  variants per function. Measure whether the saved execution time repays
  compilation within a real session.
- Guard assumptions about fields, metatables, aliases and callees. On a guard
  miss, resume the exact general operation in the selected adaptive mode.
  Record live values, virtual objects, roots, exception state and the next
  instruction. Never repeat a completed save, callback or other effect.
- Install compiled entries between calls first. Let existing frames finish.
  Add changes inside running loops only after proving continuation and root
  maps. Retire code after every active frame and callback releases it.
- Key any permitted cache by image digest, runtime and module ABI, backend
  revision, flags, OS, architecture and CPU features. Reject stale entries.
  A required AOT artifact that fails validation is a launch error.

Force every guard to fail during validation. Exercise recursive calls,
suspended tasks, collection, replacement of a callee, host reentry and guest
shutdown. Match the reference result and ordered effects exactly. Report
compile failures separately from ordinary guard misses.

### 6. Migrate consumers and delete superseded paths

Maintain the [consumer inventory](consumers.md) with each current image hash,
source and lock availability, required features, replacement revision, parity
results and remaining blocker. Include the CLI, inspector, standalone player,
`emit-native`, package builder, embedded guests, Linux, Android, browser, other
supported players, module registry, update flows, examples and cached images.

| Existing code | Replacement required before removal |
| --- | --- |
| Repeated frontend or emitter optimizations | Shared pass with equivalent semantics and evidence from multiple frontends |
| Handwritten x86 loop generation and scalar traces | Chosen backend covers the same operations, exit states, latency and target CPUs |
| Image translator and C generator | Replaced by `emit-native` and [LLVM lowering](llvm.md). Keep the image-only, stdin and embedding checks. |
| Redundant native emitters and cache formats | Selected build route supports all required targets, debugging, native modules and repeat builds |
| ZX03 writer, readers and version switches | Rebuilt and verified consumers, matching loaders, explicit unsupported-version diagnostics and migration documentation |

1. Inventory before deleting. Map each proposed deletion to the exact files,
   callers and replacement tests. Keep the portable executor, common runtime
   and host providers as supported components.
2. Rebuild from source and locked dependencies. A binary-only app without a
   verified migration route blocks retirement for its consumer. Record it by
   name. Preserve package IDs, saved state, protocol bytes and module identity.
3. Stage matched loaders, images and manifests together. Test an upgrade with
   real existing saves, interrupted staging, a stale cache and an incompatible
   image. Activate the complete set atomically. On failure, stop the update
   and report which component failed. Never silently launch an older image.
4. Remove superseded code, flags, build dependencies, packaging branches and
   stale documentation in reviewable changes. Search the tree for remaining
   callers. Repeat verification from a clean build and empty caches.
   Confirm that earlier images produce a rebuild diagnostic.

## Acceptance and reporting

Use the existing [conformance matrix](../zx03/acceptance.md#conformance-matrix),
[coverage suites](../../tests/coverage/README.md) and
[Shovey harness](../../tests/benchmarks/applications/shovey/README.md).
Run heavy suites individually. Extend the harness to label a new mode before
measuring it. Keep candidate reports separate from published results.

| Question | Required evidence |
| --- | --- |
| Is it correct? | Run `make check`, `npm run coverage:conformance` and the affected language, module, UI and platform suites. Compare source, reopened image and each declared tier against independent references. Require zero unexplained mismatches. |
| What actually ran? | Record image and binary hashes, compiled and interpreted calls and bodies by app, module and harness. Separate host costs. Include helper calls, checks, allocations, collection, guard exits and peak live bytes. |
| Is core logic faster? | Compare move, setup and encoding medians, all 176 boards and save digests, module benchmarks and an unrelated language workload. Track cleverWASM successes, failures and a fixed common subset independently. |
| Is the whole game faster? | Follow the [Linux contract](../zx03/acceptance.md#linux-shovey-performance-contract) with stock LÖVE and LuaJIT, identical files, actions, frames, audio, save durability and final state. Keep every alternating pair. |
| Does it start smoothly? | Report build time, cold and warm start, time to first input, p95 frame interval, worst frame, compiler stalls, peak resident memory, package and cache size on each device. |

**Existing 2× rule.** In a valid batch of seven launch-to-exit pairs, sort each
side independently. Twice the fourth ZX time must be at most the fourth LÖVE
time using unrounded values. Missing or invalid runs invalidate the verdict.
Report misses. A phase ratio cannot replace the full-game result.

**Proposed engineering targets.** Freeze these after measuring baseline noise
and before comparing candidates. First halve the gap to LuaJIT in move
processing, then reach parity. At the recorded medians, the first target is
138.932 ms or less for the same actions. Recalculate it against same-run
controls. Require a second consumer to improve beyond measured noise. Seek
three independent passing batches before describing 2× as repeatable.

For Android, start with 30 cold and 30 warm opens per configuration on the
same device and guest. Compare median and p95 against the current portable
path. Investigate any regression above 5% in p95 input latency, p95 frame
interval or peak memory. Repeat under matched thermal conditions and hold
promotion if a regression persists without an explicit tradeoff decision.
Report absolute milliseconds and bytes alongside percentages.

## Implementation handoff

The [15:22 UTC Linux Shovey batch](suites/shovey-scalar.md) measured a
1.976× rendered speedup. ZX04 AOT took 688.601 ms and LÖVE with LuaJIT
1,360.766 ms. Only one pair reached 2×. The unrendered 176-level replay
still favors LÖVE, with the largest gap in move processing. The
[controlled classifier comparison](suites/scalar-calls.md) reduced median
move CPU time by 9.5% across ten pairs. Both runtimes produced the same boards.

A [separate replay](move-checks.md) reduced median action CPU time by 8.05%
with guarded Lua modulo and numeric result reuse. All 176 boards matched.

The [first shared optimization](first-pass.md) reuses identical typed
expressions within a basic block. The reopened ZX03 graph preserves the
change. This experiment needs no format revision.

The [private call measurements](inline.md) cover two numeric callers, the saved
images, original C and Wasm controls, indirect calls and the callback suite.
Keep this optimization in the shared compiler with no backend switch.

The [integer and view experiments](word-ranges.md) trace the C99 conversions,
measure the six guarded Lua field reads and compare a mutable view with the
existing representation. The existing operation IDs preserve the tested semantics in ZX04.

The [native backend comparison](native-probe.md) isolated byte-view access
as the largest cost in the numeric fixture. Both executors now borrow a
checked view for pure loops. A shared proof moves bounds checks to batch
entry for unit-stride scans. Packaged C improved on both the mixed fixture
and Adler-32. Portable medians changed by less than 1% in the slower direction.
Callback mutation, detachment and index boundary checks passed.

The [callback and JIT experiment](reentry.md) covered a real byte module,
allocation, mutation, collection, exceptions, target changes and recursive
entry. It found no consistent advantage from adding a second code generator.
The follow-up [LLVM migration](llvm.md) measures the cost of replacing C. The
Cranelift modes are isolated experiments.

- [x] Measure [Inner Breeze on ARMv7](adaptive-guest.md#presentation-with-identical-images)
      with the same host and downloaded Pacer bytes. In both modes, 30 cold
      and 30 warm opens produced a presented frame and an acknowledged round.
      Offline reopening preserved the count. Adaptive first-input p95 and peak
      memory exceeded the 5% investigation threshold.
- [x] Check [signed updates on ARMv7](adaptive-guest.md#download-and-replacement-on-armv7),
      including interruption, identity rejection, revocation, changed grants,
      rotation and a fresh guest instance after close.
- [ ] Complete the [remaining integration checks](portable-guest.md#inner-breeze-integration-gates-2026-12-16-review)
      on physical ARM64 and establish eligibility for each distribution channel.
- [x] Trace calls in a real multi-module app. The [saved Shovey image](suites/shovey.md#calls-in-the-saved-image)
      accounts for all 703 entered functions across a graph of 207 modules.
      Compare it with the [two numeric callers](inline.md) before broadening
      binding analysis to executable initializers or replaceable exports.
- [x] Verify [suspended frames and guest shutdown](adaptive-guest.md#replacement-and-suspended-native-calls)
      on Linux x86-64 and Android ARMv7, including close during broker
      reentry. The Android memory and distribution gates remain open.

Each milestone ends with the tested revision, raw evidence, regressions,
unsupported cases, decision and the next unresolved question. Track source
changes, CI, published results, releases and device installs separately.

## CUI registry example

The [sampling console](../../examples/cui/README.md) uses the C99 entry from
[CUI `45c2c38`](https://git.waozi.xyz/ziran/cui/commit/45c2c38f2bd443c00d6e3582eff8ab7aa69626b0).
The [original SDK integration](https://git.waozi.xyz/ziran/ziran/commit/0a44ab20e)
passed six frontend checks and 20 browser interaction checks.

Registry generation 25 published this revision with
[SDK `673d1d5f7`](https://git.waozi.xyz/ziran/ziran/commit/673d1d5f7e3e4e787cdcde50b7f0a887525fc27a).
An anonymous `ziran update` generated the [lockfile](../../examples/cui/ziran.lock).
A clean `ziran install` restored the same ZX04 image. The manifest and all 52
locked files matched their SHA-256 digests, including the TypeScript declarations
and native CUI provider sources.

The Lua example uses `require("ziran/cui/cui")` to resolve the installed entry.
The old dotted name compiled into a runtime lookup and left CUI out of the image.
With [SDK `fe4ec5dc7`](https://git.waozi.xyz/ziran/ziran/commit/fe4ec5dc777f15f695c3f72eafae9c6df887b7cc),
the installed declaration check and both `ziran check` runs passed. Inspection
of the TypeScript and Lua console images showed `modules/ziran/cui/cui.zx` in
both. Each image built as a Linux executable and rendered its controls and
chart on a private display.
Selecting **Record sample** redrew the charts and increased the counts from
7 to 8 in TypeScript and from 4 to 5 in Lua.
