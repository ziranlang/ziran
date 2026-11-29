# Delivery milestones and plan review

The ten step files define **what** 100% means. This file defines the **order**
in which their checklist items are closed, so that real execution and speed
evidence arrives in stages instead of only after every platform, object format
and profiler is finished. No milestone below changes a step's exit gate, and no
milestone is the completed upgrade; only [step 10](10-inspection-performance-and-cutover.md)
can declare that.

## Review of the ten-step plan (2026-11-12)

What the plan gets right:

- One verified portable instruction program (LIR) feeds the interpreter, the
  ZX container; native always reads verified ZX before encoding. Listings are views of encoder records,
  not a write-and-reparse stage.
- Every boundary is verified and bounded; unsupported constructs fail
  explicitly instead of silently falling back to another engine.
- The [gap policy](gap-policy.md) makes missing work observable: a gap has a
  stable error and an open matrix cell, never a substituted engine.
- Measurement rules (Alpha physical host, raw samples, symmetric 1.5×IQR) are
  strict enough to make the final comparison trustworthy.

What needed to change:

1. **Big-bang completion.** The owner's requested ZX speed comparison was gated
   behind step 10, which also requires AArch64/ARMv7/Windows/macOS/wasm
   backends, COFF/Mach-O linkers, signing and profiler integration. Nothing
   measurable would reach the owner until all of that existed. The milestones
   below deliver labeled interim comparisons on the first platform row.
2. **The baseline came last.** Step 10 says to preserve the old engines'
   "before" measurement before replacing them, but scheduled it at the end.
   The plan now requires a direct physical-host baseline at milestone M0 and
   rejects virtualized receipts.
3. **Breadth without a target workload.** Lowering grew construct by construct,
   while the actual comparison workload, [`bench/zx_compare.zi`](../bench/zx_compare.zi),
   still cannot lower: it needs `#foreign host_api` calls and string values.
   Step 03 work is now ordered by a measured corpus-coverage report, starting
   with the benchmark workloads.
4. **Two native code paths existed.** The old LIR-to-x86-64 encoder and the
   [machine IR](machine-ir.md) boundary had overlapped, so every native feature
   risked being implemented twice. They have been merged onto the machine-IR
   path and the old encoder is deleted; new native features land only there.
5. **Speed-critical shortcuts were not tracked as debt.** Native procedure and
   pointer tokens were dispatched by a linear scan, native code was stack-slot
   only, and native `Fuel` emitted no bytes. These became M2 exit criteria and
   are done: a pointer token carries its slot, version and offset and is checked
   in constant time, a procedure value is a code address called through a
   register, values live in allocated registers, and `Fuel` decrements the
   instance counter at loop headers and function entries.
6. **Stale status.** Step 05 was still "planned" after the revision-28
   container landed, and the README listed the container and machine IR as
   wholly outstanding. The statuses now match the code.
7. **Unbounded extras.** The textual-listing re-assembler, the GNU inline
   assembly template surface, 32-bit x86 and RISC-V are post-cutover
   extensions unless the step-01 matrix names them as maintained rows.

Recorded decision: the checked-IR-to-LIR adapter stays in C
([`compiler_zir_lower.zi`](../cmd/compiler_zir_lower.zi)) because the checker's
program records are C structures. Everything after LIR (verifier, codec,
engine, optimizer, machine IR, encoders, container, linker) stays in Ziran.
Step 03's proposed `compiler_lower*.zi` modules apply only if the checker
itself moves to Ziran.

## Rules that apply to every milestone

- A new language feature lands in LIR, the verifier, the codec and the portable
  engine first. Native support follows on the machine-IR path.
- Each row of the platform matrix is cut over separately. A row switches its
  default to the new format only after its own gate passes. Before that switch,
  the direct target is a named Gap and fails; an explicitly selected legacy
  command remains a comparison tool, never a fallback.
- Portable, native, Wasm, C and Go execution are separate targets. A request for
  one never routes to another. Missing CPU features, host services, `#asm`
  variants, parallel/GPU support, object formats or loaders are preflight errors.
- Every Gap has the stable diagnostic and side-effect-free negative fixture
  required by the [gap policy](gap-policy.md). A fallback, downgrade, skip,
  emulated run or legacy-engine result cannot close a milestone.
- Interim measurements follow every rule in step 10, are labeled *interim*,
  and never replace the final full comparison.
- Hostile-input hardening is mandatory at trust boundaries (ZX container and instruction
  decoders, loaders, host results). Internal stages rely on the verifier
  instead of duplicating its checks.

## Milestones

| Milestone | Scope | Exit evidence |
| --- | --- | --- |
| **M0** Integrate and baseline | Land the in-flight slices behind one passing local `make check` and `make check-bootstrap`. On Alpha's physical host, measure the old portable VM and old TinyCC native ZX with the M1 workloads, hashing and preserving the exact old binaries. | Green local suites; baseline receipt with raw samples under `bench/results/`. |
| **M1** Workload-complete portable path | Typed host capability calls (`s64 -> s64` first, then scalar/string/record signatures), in-bundle `--bind` providers, immutable strings (literal, copy, `.count`, checked index), runtime global initializers. The revision-28 container lists capabilities recomputed from reachable `HostCall` instructions. Add a C embedding API for the new engine (open, list capabilities, bind, run with fuel) that the existing comparison harness can drive. Unsupported operations are Gap diagnostics, not calls into the old VM. | Corpus-coverage report shows every benchmark workload lowering; source, saved IR and new ZX agree with the oracle; negative fixtures account for every remaining Gap; **interim comparison 1**: explicitly selected new portable engine vs explicitly selected old VM. |
| **M2** Register-allocated x86-64 | Liveness, linear-scan allocation with splitting and spilling, a post-allocation verifier, and machine-IR-to-x86-64 encoding that reuses the existing byte encoders. Fuel at loop back-edges and calls. Constant-time token dispatch. | Every x86-64 fixture passes on the sole machine-IR path; no alternate native encoder remains. |
| **M3** Native ZX on Linux x86-64 (first cutover row) | In-memory loading with W^X pages, relocation of the same encoder output, host trampolines, stack and fuel checks, and a content/CPU/backend-keyed cache. `ziran run app.zx` runs revision 28 natively on linux-x86_64; unsupported native features fail preflight without starting the portable engine. | Full local suite on the new default for that row, including no-fallback negative fixtures; installed tool verified; **interim comparison 2**: explicitly selected new native ZX vs the M0 TinyCC native ZX receipts, plus AOT and C controls. |
| **M4** ARM rows and direct wasm | AArch64 and ARMv7 (USB Moto) machine targets, and direct wasm lowering from LIR. Each row is cut over separately. | Per-row execution evidence; Moto comparison on the device. |
| **M5** Objects, linker and foreign libraries | Relocatable ELF/COFF/Mach-O, archive reading, external C ABI and foreign libraries, Windows/macOS ABIs and required signing. | Step 07/08 rows with real launches. |
| **M6** Inspection closure and final cutover | Unwind/debug/profiler mapping and the owner's **full before/after ZX comparison**. The TinyCC/generated-C ZX path is already removed. | The step-10 completion receipt. |

## Current position

The experimental `zi2zx` pipeline now optimizes verified LIR before producing
ZX, and native source compilation serializes and reads those same ZX bytes.
The standalone instruction artifact/CLI is removed; source LIR remains an
inspection view. Direct Linux x86-64 hello has short constants, fallthrough
edges, frame-free literal writes and compact adjacent read-only file data.
Retained tests require text below 200 bytes, ELF below 1.5 KB and valid retained
function extents, with inlined platform service declarations omitted rather than trap
aliases. Pointer token runs lower with bounds-checked base/index arithmetic.
On the machine-IR path, native code consumes the same fuel checkpoints as
the engine (loop headers and function entries) and AOT executables start with
the same unbounded budget as a bundle run (`zx2native --fuel N` sets one).
Every calling function checks a stack limit and traps on runaway recursion.
Host calls pass and return records, arrays and strings, and the optional ZX
debug attachment (`zi2zx --debug`) gives native maps and native trap
diagnostics source lines. Wasm lowers the same verified ZX, both for
`zx2wasm` and for the bundle Wasm tier.

Every Linux x86-64 AOT image carries `.eh_frame` with `PT_GNU_EH_FRAME`, and
`zx2native --emit perf-map` publishes a bounded profiler map (M6a,
2026-11-24).

The current ZX format is revision 30. It retains ordered native assembly
variants and a recomputed target-only procedure count, and adds C linkage
metadata with naturally aligned record storage. The
semantic bundle writer and reader, the portable VM with `run --vm`, `BundleUsePortableVm`,
`BundleInstantiatePortable`, `libziran-vm.a`, bundle libraries, TinyCC and the
generated-C native ZX route are removed. On linux-x86_64, `ziran run app.zx`,
`zi2zx run` and the embedding API's `Auto` policy load the bundle's verified
program as native code into W^X memory, with the engine's pointer, freed-block
and bounds checks; a bundle native code cannot run fails before it starts with
a named gap, and nothing falls back to the engine. A browser with the Wasm
provider runs the Wasm tier and other CPUs the engine. The old VM and TinyCC
measurements survive as the M0 baseline receipts.

Tier-0 check elision (2026-11-15, trust-tier steps
0-2): `cmd/compiler_lowered_proven.zi` computes, once per verified program,
each pointer's root (a global, or an `allocate` in the same function) and the
fixed-array indices an interval analysis proves in range. x86-64 lowering
turns a load, store or zero through a rooted pointer into `PointerDirect`
(the root's raw start plus the token's offset); `MachineVerify` rejects any
memory access whose address is not a `PointerResolve`, fresh `ArenaAllocate`
storage or a `PointerDirect` it re-derives to the same root, and
`zx2wasm` reads the same index proofs. A fact carries the pointer's room
(bytes to its root's end that every execution may reach), so a direct read
of a constant text through its view is covered too, and x86-64 drops the
index check of an element proven below its bound (`ElementAddress` with an
immediate bound). `tests/proven_pointer_cases.zi` prints the per-fixture
counts and holds the hostile twins.

M0 integration is done (2026-11-15): the allocator fix, the AArch64
encoder, the native default with checked pointers, the self-hosted C-backend
build/cache/process ports and the legacy deletions are committed. M4's first slice, the explicit
[target registry and preflight](07-architecture-and-platform-coverage.md#target-registry-and-preflight),
lists every CPU/OS row with its gap-policy state; no row is Implemented yet,
so every general registry selection fails preflight with
`assembly.gap.target-unimplemented`. `zx2native` implements
`--target x86_64 --platform linux` (ELF) and, as M5's first slice,
`--platform windows` (PE32+ through kernel32) through the machine-IR pipeline;
other target rows fail with the stable native platform-service gap before
input or output, and AArch64 encodes machine code but has no AOT ELF writer. The revision-28 container, frame-local
`Allocate`, local scalar address-taking and the pre-allocation machine-IR
boundary are implemented. On Omega on 2026-11-15, with native as the
linux-x86_64 default, a clean clone of master passes `make check-bootstrap` and
265/266 of the full `make check`. The one failure is `zstd_go`, which needs
Go 1.25 (Omega has 1.24.4). Native code does not re-check a pointer's element
type: the load-time verifier makes a wrong-type access unrepresentable, and
`tests/verified_loading_cases.zi` shows a retyped load refused by the reader,
`zi2zx run` and `zx2native` before any native code (M3 step 2, closed).

M3 is done (2026-11-15). Interim comparison 2 ran on Alpha's physical host at
`31d291f3` with all 72 samples oracle-verified and the M0 TinyCC rows
byte-identical to their receipt:
[`bench/results/zx-compare-alpha-physical-native-2026-11-15.json`](../bench/results/zx-compare-alpha-physical-native-2026-11-15.json),
summarized in [Interim comparison 2](../bench/zx_compare.md#interim-comparison-2-native-zx-on-linux-x86-64-2026-11-15).
Warm native ZX medians were 0.0483 ms scalar and 0.0633 ms structured per
entry: 11.1× / 16.1× faster than the portable engine, 2.82× / 1.48× slower
than the M0 TinyCC native tier (0.0171 / 0.0427 ms), and about 10× slower
than the C control (0.0046 / 0.0063 ms). M0's Alpha physical-host baseline
and M1's portable-engine comparisons are in
[interim comparison 1](../bench/zx_compare.md#interim-comparison-1-new-portable-engine-2026-11-12)
and the [final pointer-dispatch cohort](../bench/zx_compare.md#final-pointer-dispatch-cohort-2026-11-13).

M1 and M2 are done (2026-11-15): typed host capability calls, in-bundle
providers, and Linux x86-64 SysV liveness, linear-scan allocation with
splitting and spilling, the independent allocated-program verifier and direct
encoding of verified machine IR. The implementation also covers
dependency-ordered once-only runtime initializers, local aggregate/procedure
address-taking, checked portable slices and string comparison, native
readonly data, the no-libc Linux x86-64 console veneer and validated typed
host values with instance-owned returned bytes, released once nothing the
program can reach names them. Resizable collection ownership, reentrant
callbacks and general native string/arbitrary-host instructions remain
explicit gaps. Open work from M4 on is in `plans/open-work.md`.

## Review of M5 and M6 (2026-11-24)

The first review's diagnosis still holds, and M5 is the milestone where it
repeats. M5's exit gate, "Step 07/08 rows with real launches", bundles four
kinds of work whose evidence is not available in the same place:

- ELF static archives and the C ABI for the Linux row are testable in this
  checkout; the archive slice landed on 2026-11-24 and `tests/machine_elf.sh`
  links, runs and rejects them.
- A real Windows launch is not available here. Wine parity is evidence that
  the PE32+ encoding, Win64 ABI, imports and unwind records are right, but it
  is emulation and cannot close a native row under the gap policy. The matrix
  needs an explicit emulated state: Wine results stay recorded as emulated,
  not as a Windows host result.
- Mach-O objects, Apple64 and signing need an Apple host and credentials.
  They should stay a named Gap in the target registry until such a host and a
  signing identity exist; implementing the container speculatively cannot
  produce the required real launch.
- The in-process loader is per row. Linux x86-64, AArch64 and ARMv7 load
  native ZX today; Windows and macOS loaders belong to their host slices, not
  to a shared "archives" item.

Order the remaining work by the evidence each item can actually produce here:

1. **M5a** Linux ELF: shared objects (done) and static archives (done). Keep
   each new C ABI shape and each archive subset behind `machine_elf.sh` plus a
   named gap for everything else.
2. **M6a** inspection closure for the Implemented rows landed on 2026-11-24
   (`bfdf3289`): every Linux x86-64 ELF carries `.eh_frame` with
   `PT_GNU_EH_FRAME` and one CIE/FDE per generated function extent, and
   `zx2native --emit perf-map` writes a bounded perf map. The debug
   attachment predates it. `tests/machine_elf.sh` and
   `tests/assembly_cases.zi` retain the checks; the other targets' unwind
   rows and full source-to-byte attribution stay open.
3. **M5b** a real Windows host run, on hardware or a dedicated CI Windows
   runner: the same `tests/zx_windows_parity_cases.zi`, with its current Wine
   rows kept as the emulated control. Until then the row stays open.
4. **Native speed** next, because it is the owner-visible deficit and the
   receipts exist. Landed: Vec growth reuses storage when nothing borrows it
   (Alpha receipt `bench/results/native-resize-alpha-matched.json`, Vectors
   checksum 94905000), unique-use Insert-in-place and record copy sharing in
   the x86-64 machine lowering, frame-storage sharing in the portable engine,
   and the dominance-scoped proof facts for bounds elision. The
   borrowed-call-argument experiment was rejected and removed
   (`bench/results/call-borrow-alpha.md`); the machine-native call form,
   routing the closure through `ProofKernel::DecideOrder`, the k-nucleotide
   copy loop, the print-heavy examples and the Alpha timing of the elision
   remain. These are Alpha-only measurements; do not queue target breadth
   ahead of them.
5. **M5c** Mach-O/Apple64 and signing, only when an Apple host and signing
   identity are available. **M5d** the Windows loader follows M5b.
6. **M6b** the owner's full before/after comparison on Alpha's physical host
   last, because it must compare the finished implementation, not an interim
   slice.

Two smaller corrections: step 08 lists a textual listing re-assembler and
every object format for all rows, while the review above intentionally keeps
only maintained target rows and treats the listing as inspection, not a
required assembler dialect; and a "real launch" must be defined in the step-07
matrix as not emulated, so no Wine, emulator or cross-compilation result is
counted as a row's execution evidence.
