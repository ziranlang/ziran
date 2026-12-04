# Native speed: measured gaps and implementation plan (2026-11-15)

The subsequent i386 emu work is recorded separately in
[the i386 execution plan](2026-11-21-i386-execution.md). It records a compact-engine
experiment and retained budget-parity tests. The unproven interpreter changes
were withdrawn before installation. Preliminary scalar-loop gains were not
reproduced by the paired physical Alpha blend measurement: the current archive
was about 4% slower than baseline. The requested 10× Rill improvement
and native i386 execution remain unfinished. Those measurements must not be
mixed with the earlier native ELF/C comparisons below.

Analysis only. No compiler or test source changed. `native` below means the
zx2native ELF; `zx` in the receipt means the instruction engine. These are
separate targets. The initial task table accidentally quoted engine times as
native times. “Calls is close to C” also needs qualification: the measured native
path constant-folds Fib(20), so it does not measure recursive calls.

## Baseline and provenance

Source: `bench/results/wasm-tier-alpha-2026-11-15-native.json`, revision
`c1e3f085056608f12bb5598a9f38cdccfac5ac97`, compiler_dirty=false. Physical
Alpha, Intel i7-8700, virtualization=none, timestamp 2026-11-15T18:54:29Z.
Load averages were **8.51/7.49/6.82 before and 8.43/7.51/6.84 after**, not quiet.
The Omega receipt is a separate host/load observation, not a controlled before
or after comparison. Use Alpha alone for the targets below.

| Kernel | C ms | Engine ms | Native ELF ms | Wasm/V8 ms | Native/C |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sieve | .043014 | .256932 | .236575 | .076771 | 5.50 |
| Records | .013878 | 4.136167 | 4.124353 | .051456 | 297.19 |
| Hash | .036158 | .173276 | .132773 | .063507 | 3.67 |
| Vectors | .043509 | .285839 | .994235 | .086227 | 22.85 |
| Calls | .011414 | .043455 | .006434 | .000146 | .56* |
| Printing | .025817 | .094008 | .334501 | .009722 | 12.96 |

Eleven raw timing samples, symmetric inclusive-interpolated 1.5×IQR filtering.
Native exclusions: Vectors [4,6], Calls [6], Printing [8,10]; the other three
exclude none. The receipt retains every raw sample. Native samples include a
process executing 32 calls, divided by 32; C, engine and Wasm time warm
in-process calls. Compilation is excluded. Native startup remains material for
Calls. Output/checksum parity was checked by the benchmark, not re-established
by this document. The earlier “10–60× faster” claim is not substantiated by a
controlled before/after run here.

The six local `build/wasm-tier/*.native` SHA-256 values match the Alpha receipt:

| Kernel | SHA-256 |
| --- | --- |
| Sieve | 1eb1de3b6088f7860a7cf67015fd0527fa74cbe2e09e288c1498b06e683e2680 |
| Records | 6de9331701d8aa888db68ecc0b1b453c726a0dda863eb00b043c4e6f8d1d4f89 |
| Hash | ba718fdfa8ed1301b4c4e421be6793e776353cccaed6751f3291d008ce40b33c |
| Vectors | 8c07b777f7fec57f11e9e689f81d41cded370e60bea01684b35b9715e8bff3a1 |
| Calls | 6c7aba944044d73292726f391b8516c94b6222c4e91047d73e0fa3fd7e069035 |
| Printing | 09ac7babc51e9c27ac528d8b83e2f867d9d987a8d380e48322c37cb8a76c1e8e |

Alpha's existing on-disk native binaries had changed by inspection time. Do not
attribute their code to this receipt. Sampling uses the matching local bytes,
transferred in memory and executed from memfd on Alpha, without replacing its
artifacts. No source rebuild is necessary.

## Static instruction evidence

Receipt ELFs have no usable symbol/debug map: `nm -n` reports no symbols;
`addr2line` cannot recover source lines. `objdump -d` alone prints no code for
these sectionless images. Decode the executable segment as a binary, rather
than counting ELF headers or data as instructions:

```sh
readelf -h -l build/wasm-tier/Records.native
nm -n build/wasm-tier/Records.native
objdump -D -b binary -m i386:x86-64 -Mintel \
  --start-address=28238 --stop-address=65546 build/wasm-tier/Records.native
```

Coordinates below are **file offsets**, not virtual PCs; the mapped ELF base is
0x400000. Disassemble from a known instruction boundary (text starts at 0x1000).
Counts exclude objdump byte-continuation lines. Loop envelopes include alternate
branch arms, failure-only trap calls and cold capacity-growth arms: these are
static code counts, never instructions executed per iteration or time shares.
`rbp` loads/stores include aggregate object traffic and ABI saves; they cannot
all be called allocator spills. No `mov r,r` self-move occurs in these envelopes.
Register transfers listed below are candidates for coalescing, not proof that
every transfer is redundant.

| Native envelope (inclusive) | Instructions | Pointer resolves (`shr 0x2c`) | Fuel sites | rbp loads/stores | Register movs | Successful runtime calls |
| --- | ---: | ---: | ---: | --- | ---: | --- |
| Records update 0x6e4e–0x10005 | 5412 | 0 | 1 | 2602/2612 | 22 | 0 |
| Records initialization 0x33b9–0x5209 | 1143 | 0 | 1 | 1074 rbp references total | 14 | 0 |
| Vectors push 0x1189–0x1584 | 250 | 3 | 1 | 27/25 | 38 | 1 conditional resize |
| Vectors sum 0x1589–0x1671 | 61 | 1 | 1 | 2/0 | 15 | 0 |
| Sieve mark 0x1695f–0x16a4a | 61 | 1 | 1 | 0/0 | 15 | 0 |
| Hash inner envelope 0x115d–0x12a4 | 83 | 1 | 1 | 0/0 | 22 | 0 |
| Printing line 0x10f0–0x138d | 178 | 3 | 1 | 2/2 | 50 | 6 output calls |
| Calls wrapper 0x103d–0x1080 | 18 | 0 | 1 | 0/0 | 6 | 0 |

Records has 5226 rbp-relative instructions in that envelope, including address
calculations beyond the loads/stores. Failure-only trap calls number 13 there,
13 in Vectors push, 6 in Vectors sum, 7 in Sieve mark, 7 in Hash and 17 in
Printing. Counting these as runtime work on successful runs would be wrong.
Whole-image resolve counts, including cold/runtime code: Records 0, Vectors 8,
Sieve 3, Hash 1, Calls 0, Printing 3. The single `rep movsb` per image is in a
shared helper, not evidence that Records aggregate copies already use it.

### Records: whole-array value copies, not allocation or checked pointers

The source updates 64 particles for 200 steps. Each particle is 32 bytes; the
array is 2048 bytes. At 0x6e9e the native code extracts four words into a new
record object. At 0x6eda it copies that record again before changing x. At
0x6f19 it starts copying **the entire 2048-byte array**, word by word through
r11, into a separate stack object before inserting the changed record. Each
2048-byte `CopyMemory` expands into 256 loads plus 256 stores. Loop-edge
aggregate transfers add more such sequences. Both y updates and conditional
velocity changes repeat this pattern; branch arms are included in the table.

The mechanism is explicit in `cmd/compiler/targets/x86_64/x86_64.zi`: `AggregateInsert`
unconditionally calls `CopyMemory(destination, aggregate, size)` before changing
the member; `CopyMemory` emits a load/store pair per eight bytes. In
`cmd/compiler/machine/regalloc.zi`, `EmitAggregateMove` skips copies only if source and
destination already name the same stack object. Scalar register allocation
alone cannot make a 2048-byte value fit into scalar registers.

C's hot particle update envelope 0x1860–0x18a3 is 19 instructions, with eight
memory operands (including an alignment nop); its generated source updates
fields directly. Wasm has the missing mechanism already:
`cmd/zx2wasm/zx_wasm_lower.c::coalesce_aggregates` shares storage for
non-overlapping aggregate lifetimes and insert results; `plan_views` reads
extracted members in place and elides the insert-back when justified. That
explains a credible structural route toward its .051 ms result. Allocation,
free and per-field PointerResolve are ruled out on the native hot path.

### Vectors: dynamic checks, aggregate header traffic and growth

The source pushes 20,000 elements, reads 20,000, then frees 20 vectors.
A successful push may grow storage through the resize veneer at 0x1af0; the
linear envelope contains the growth arm, not one resize on every push. There
are three such call sites across the outer kernel envelope, including cleanup.
Resolve/check machinery is substantial even when capacity suffices; the sum
loop has one complete resolve per element and no runtime call. The 27 loads
and 25 stores in the push envelope also show Vec header and saved-value traffic.
Do not collapse these into a claim that allocation dominates without samples.
C's sum loop is six instructions at 0x1a00–0x1a17, one memory operand; it calls
realloc on growth and free on cleanup. Wasm's range/check elimination and
aggregate storage reuse avoid part of the native work. Dynamic vector tokens
may change after resize: Tier-0 facts cannot be carried across it unchecked.

### Sieve and Hash: check and instruction-selection overhead

Sieve's inner marking envelope has one resolve, one fuel decrement and no rbp
spill traffic. C's marking envelope is five instructions at 0x1800–0x1811;
there is a direct byte store. Native also emits a large unrolled initialization
(the image is 94,336 bytes), so zeroing and code size deserve separate attention.

Hash similarly has one resolve and one fuel check inside its byte loop, zero
rbp spills and no successful calls. C's byte loop is six instructions at
0x1920–0x1931. The native 83-instruction envelope includes loop-control arms;
C's xor/multiply dependence still limits the gain even after removing checks.
The global text token and loop index range are strong candidates for the
verifier-backed facts in trust-tiers Step 1. Compare/boolean materialization
(`cmp; setcc; movzx; test; branch`) is another avoidable cost where flags can
flow directly to a branch.

### Calls: folded workload, not recursion evidence

Native wrapper instruction 0x106a loads immediate 0x1a6d (6765); 32 iterations
sum that constant. The kernel at 0x10c4 returns the same immediate. A recursive
Fib body remains in the image at 0x10cb, but the timed path never calls it.
Its two recursive call sites, fuel and stack checks are therefore irrelevant
to the reported .0064 ms. Wasm's .000146 ms also requires workload inspection
before interpreting it as call throughput. C still has a call-containing Fib
implementation. Use runtime-varying input before evaluating a call-ABI fix.

### Printing: syscall granularity before register tuning

One source line becomes six successful output calls: three string-write calls
at 0x13c5, two integer-format calls at 0x142f, one bool-format call at 0x1488.
Each ultimately reaches the write veneer, so 100 lines means at least 600
write operations per kernel (partial writes/EINTR can add more). There are
three constant-text pointer resolves per line. C's 14-instruction loop at
0x1ee0–0x1f11 makes one printf call per line with libc buffering. Wasm's host
output path likewise differs from native's direct syscalls. The time ratio
therefore includes output buffering policy; it is not solely compiler quality.

## SIGPROF sampling (local diagnostic test on Omega)

The Alpha queued sampler was cancelled with SIGTERM while still queued; its
local SSH wrapper finished with status 143. It did not run later as a duplicate.
The coordinator then selected Omega for diagnostic sampling only. Alpha remains
the timing baseline; these are not cross-host speed measurements. No build was
needed: the sampler used existing receipt-matching ELF bytes from
`build/wasm-tier/`, executed via memfd. No shared build outputs were changed.

Omega: AMD Ryzen 9 9950X, physical host (`systemd-detect-virt`: none), load
11.72/11.98/9.00 both before and after. Invocation:
`env -u DISPLAY -u WAYLAND_DISPLAY build-queue -- python3 -u -c SAMPLER`.
The sampler forks a traced child, injects setitimer(ITIMER_PROF, 1 ms) at entry
using ptrace, restores the original instruction/registers, and counts RIP on
SIGPROF stops while suppressing delivery. Each process executes the original
32-call benchmark wrapper; stdout is /dev/null. Cap: 150 samples or 30 runs per
kernel. It completed with status 0; all 162 child processes exited 42.

| Kernel | Runs | Samples | Attribution |
| --- | ---: | ---: | --- |
| Records | 12 | 150 | 150/150 in 0x406e4e–0x410005 aggregate update envelope |
| Vectors | 30 | 62 | 42 resize veneer; 14 push envelope; 3 sum envelope; 3 outer growth/control |
| Sieve | 30 | 0 | process shorter than effective profiling tick; no sampled attribution |
| Hash | 30 | 0 | same resolution limitation |
| Calls | 30 | 0 | constant-folded path and startup; no sampled attribution |
| Printing | 30 | 0 | short process; no sampled attribution |

Records samples cover the word-copy sequences throughout the update region,
for example PCs 0x406f04, 0x407d8d (2), 0x408c79 (2), 0x40f021 (2) and
0x40fdc7 (2). There are no allocation or resolve sites in that region. Samples
confirm the region dominates; they do not mean every instruction there is a copy.

Vectors has **42/62 (67.7%)** samples in runtime resize, 14/62 (22.6%) in the
push envelope, 3/62 (4.8%) in summation, and 3/62 (4.8%) in outer growth/control.
Full raw Vectors histogram (virtual PC: count):

```text
401bd6:23 4019b7:1 401b8f:9 4015b0:1 40165a:1 4019c2:2
4011bd:1 401479:3 401574:1 401456:1 401b8a:7 40156c:1
401b45:2 40154e:1 401513:1 401191:1 401607:1 401b96:1
4014f1:1 401516:2 4011d7:1
```

At 0x401b88 is mmap; samples at 0x401b8a and 0x401b8f follow it.
At 0x401bd4 is munmap; 23 samples at 0x401bd6 follow it. A further two at
0x401b45 follow the free-only munmap. Timer signals charged during a syscall
can be delivered at its return; do not attribute those ticks to the following
`test` or metadata store. **The resize implementation's mmap/copy/munmap policy
is the leading sampled Vectors cost**, not an allocation on every push.
`cmd/compiler/objects/machine_elf.zi::WriteRuntime` contains this veneer;
`cmd/compiler/targets/x86_64/x86_64.zi::Resize` calls it and then updates checked-pointer slots.

A 1 ms requested timer has coarser effective scheduling granularity here.
Zero samples in four kernels is not zero runtime cost. Their analysis remains
static, with the Alpha receipt providing elapsed times. The bounded sampler
is diagnostic, perturbs execution, and is too sparse for fine differences or
cross-host extrapolation. Future same-host A/B runs should budget at least
±3–10% noise (more under contention), retain raw samples, and seek repeated
confidence before accepting small gains. No speedup was measured by this task.

## Ranked fixes and acceptance contracts

Expected gains below are hypotheses for the baseline Alpha workload, not
measured promises. Do not multiply them blindly: several remove the same work.
All implementation assignments use Claude/Codex. Each needs verified machine
IR, named diagnostics, parity and hostile counter-tests; no silent unchecked
native shortcut is acceptable.

1. **Aggregate storage coalescing and views (L, Claude/Codex high).**
   Files/functions: `cmd/compiler/machine/regalloc.zi::EmitAggregateMove`, stack-object
   placement and liveness; `cmd/compiler/machine/machine_lower.zi::LowerMemory`;
   `cmd/compiler/targets/x86_64/x86_64.zi::AggregateInsert`, `AggregateExtract`, `CopyMemory`.
   Reuse the Wasm `coalesce_aggregates`/`plan_views` analysis pattern, with
   verifier-visible ownership and liveness. Share slots only after the old value
   dies; preserve snapshots, aliasing, branch-edge parallel copies and cycles.
   Expected: 20–80× Records initially; 1.05–1.3× Vectors overall if header
   traffic shrinks; sampled allocator work limits the ceiling.
   Ziran test: extend retained regalloc/aggregate fixtures with a 64-record
   nested update, an old-array snapshot used after insertion, loop parameters,
   branches and copy cycles. Done: checksum 68788; no 2048-byte copy in the
   common x/y update path; old snapshots unchanged; static byte-traffic counters
   and allocation verifier agree; Records reaches <=15× C before further tuning.

2. **Reuse allocator storage instead of mmap/copy/munmap per growth (M/L,
   Claude/Codex high).** Files/functions:
   `cmd/compiler/objects/machine_elf.zi::WriteRuntime` resize veneer;
   `cmd/compiler/targets/x86_64/x86_64.zi::Resize/ResizeSlots`; preserve the existing typed
   resize contract and checked slot/version rules. Introduce bounded reusable
   allocation storage or a capacity-aware native allocator. Do not assume that
   an address remaining unchanged keeps old aliases valid: successful resize
   must obey the existing invalidation semantics. Preserve zeroing, contents,
   overflow diagnostics and failure leaving the old allocation live.
   Expected: 1.5–3× Vectors, not an unlimited gain; eliminating all sampled
   resize cost would cap improvement near 3.1× on this sample distribution.
   Ziran test: extend retained native resize cases with repeated growth/shrink,
   freed/reused storage, stale aliases, alignment, allocation failure and content
   preservation; run the Vectors checksum 94905000. Done: materially fewer
   mmap/munmap calls under repeated growth, stale aliases trap, allocator state
   remains bounded, full native/parity suites pass and Alpha improves >=1.5×.

3. **Proven checks and stable-loop resolve reuse (M/L, Claude/Codex high).**
   Implement trust-tiers Step 1 in `cmd/compiler/opt/opt.zi`,
   `cmd/compiler/machine/machine_ir.zi`, `cmd/compiler/machine/machine_verify.zi` and
   `cmd/compiler/machine/machine_lower.zi::LowerResolve/LowerMemory`; consume facts in
   `cmd/compiler/targets/x86_64/x86_64.zi::PointerResolve`. Constant global text and bounded
   fixed-array indices can lose checks only with slot/version/liveness/extent/
   writability obligations proved. For vector summation, hoist only what remains
   valid until the next resize/free/unknown host call; this is beyond blanket
   constant-token elision. Expected: 1.5–3× Hash/Sieve, 1.2–2× Vectors after
   allocator work, little
   direct Records gain. Ziran test: proven constant/range cases paired with
   stale alias, freed/resized storage, read-only store and out-of-range indices.
   Done: expected resolve counters fall; hostile twins still trap; no surviving
   unchecked address without the machine verifier's fact.

4. **Coalesce one formatted line before output (M, Claude/Codex high).**
   Files: `cmd/compiler/machine/machine_lower.zi` service lowering and native console
   emission in `cmd/compiler/objects/machine_elf.zi::WriteRuntime` (with any required
   instruction encoding in `cmd/compiler/targets/x86_64/x86_64.zi`). Format a bounded line
   into owned scratch and
   send it through the existing partial-write/EINTR-safe veneer. Preserve exact
   text, integer widths, bools and trap behavior; do not buffer arbitrary output
   indefinitely. Expected: 3–8× Printing, negligible compute-kernel gains.
   Ziran test: retained console cases with the 100-line fixture, signed extrema,
   long fragments and injected partial writes/EINTR. Done: byte-identical
   stdout, common-case write count <=100 per kernel, <=4× C on Alpha.

5. **Copy/zero code-size selection (M, Claude/Codex high).**
   `cmd/compiler/targets/x86_64/x86_64.zi::CopyMemory/ZeroMemory`: after removing unnecessary
   copies, choose bounded inline or loop/rep sequences for the remaining large
   transfers; obey register clobbers, overlap semantics and the machine verifier.
   A compact copy alone still moves unnecessary kilobytes in Records, so rank
   it after storage reuse. Expected 1.1–2× affected kernels plus smaller images.
   Ziran test: aligned/unaligned copies, sizes around 1/2/4/8 and threshold,
   exact self-copy, zero-length and any supported overlap. Done: same bytes,
   reserved-register invariants, reduced image size and no Alpha regression.

6. **Scalar transfer and compare/branch selection (M, Claude/Codex high).**
   `cmd/compiler/machine/regalloc.zi::BuildIntervals/SplitAt/Assign/EmitTransfer` and
   `cmd/compiler/targets/x86_64/x86_64.zi` compare/branch encoding, coordinated with
   `cmd/compiler/machine/machine_lower.zi::LowerControl`. Prefer direct flags-to-branch
   where flags liveness proves validity; coalesce scalar moves without hiding
   fixed-register constraints. Expected 1.1–1.5× compute kernels, less Printing.
   Ziran test: flags live across intervening arithmetic, signed/unsigned boundary
   branches, call clobbers, pressure and copy cycles. Done: allocated verification
   passes; instruction counts fall; no check or branch changes semantics.
   Fuel remains enforced; batching/hoisting fuel is a separate semantic change,
   not authorized merely by a trusted pointer proof.

For compiler implementations run relevant retained Ziran cases plus
`env -u DISPLAY -u WAYLAND_DISPLAY build-queue -- make check` and
`env -u DISPLAY -u WAYLAND_DISPLAY build-queue -- make check-bootstrap`, one
queue job at a time. Re-run `build-queue -- python3 bench/wasm_tier.py --samples
11 --output <approved-result-path>` on physical Alpha with matching source,
record actual load, raw samples, exclusions and hashes. Tests are proposed here;
none of these compiler fixes has been implemented or tested by this task.

## Realistic targets after fixes 1–3

| Kernel | Baseline native/C | Target native/C | Reason/limit |
| --- | ---: | --- | --- |
| Records | 297.19 | 4–15 | remove whole-array traffic; remaining scalar/branch costs |
| Vectors | 22.85 | 3–8 | coalesce header storage, reuse stable facts; keep growth checks |
| Sieve | 5.50 | 2–4 | prove bounded accesses; initialization/fuel still present |
| Hash | 3.67 | 1.5–2.5 | constant global and range facts; serial hash dependence |
| Printing | 12.96 | 10–13 | top three retain per-fragment syscalls; fix 4 targets 2–4× C |
| Calls | .56* | no recursion target | fixed-input constant folding; repair experiment first |

These ranges require all stated proof coverage, especially stable vector
facts. A Step-1 implementation limited to constant pointers will not reach the
Vectors range by itself. Call throughput needs a new runtime-input experiment,
not a target inferred from this folded fixture.

## Status: fixes 1 and 5 for Records (2026-11-15, Omega)

Implemented in `cmd/compiler/machine/machine_aggregate.zi` (planning) and
`cmd/compiler/machine/machine_lower.zi`, `cmd/compiler/targets/x86_64/x86_64.zi`,
`cmd/compiler/targets/x86_64/x86_bytes.zi`. Owner direction for fix 1: speed first, keep only
the guardrails correctness needs, so no new verifier obligations were added.

- Storage: aggregate values with non-overlapping lifetimes share one frame
  object (the zx2wasm `coalesce_aggregates` rule), so an insert whose source
  dies writes only its member and block parameters reuse their arguments'
  object. Real copy cycles keep a temporary, now of the aggregate's own size.
- Views (x86-64): an extract read only by extracts in its block is read in
  place through an address computed by `StackAddress` and
  `FieldAddress`/`ElementAddress`; a dominating view with the same storage
  and member shares that address. A changed view is stored in place and its
  put-back emits nothing. Dynamic indices use the shared LIR facts' proven
  bound (no check) or keep one check per address.
- Copies and zeroing of 64 bytes or more run a 16-byte `movups` loop with an
  indexed operand; Records keeps no copy that large, Sieve's image falls from
  94,336 to 8,320 bytes.

Receipts: `bench/results/wasm-tier-omega-2026-11-15-records-before.json`
(revision 7ac6643d, load 16.2/16.8) and `...-records-after.json` (revision
c0efdfd5 plus this change, load 11.5/11.9), 11 samples, both on Omega with
other lanes' uncommitted work in the tree.

| Records | C µs | zx engine µs | native µs | Wasm µs | native image |
| --- | ---: | ---: | ---: | ---: | ---: |
| before | 9.38 | 1858.32 | 1951.25 | 18.48 | 69,760 B |
| after | 8.66 | 29.20 | 32.18 | 17.00 | 12,416 B |

Direct repeated runs after the receipt measured native 25.4 µs (32 calls per
process, start included) and the zx engine 28.9 µs, about 2.9× and 3.4× C.
The update loop is now C-shaped for memory: one proven address per particle,
then load/add/store of x and y. The rest of the gap to Wasm is scalar code
outside fix 1: each compare becomes `cmp; setcc; movzx; test; jcc`, constants
are moved into registers before use, jumps to the next block remain, and the
per-iteration fuel decrement in memory stays enforced. Those belong to fix 6.

## Status: fix 6, step 1 — compare, branch and immediate selection (2026-11-15, Omega)

`cmd/compiler/machine/machine_select.zi` plans x86-64 selection per LIR function
before lowering: constants fitting a sign-extended 32-bit field become the
right operand of integer compares and add/subtract/and/or/xor/multiply (a
commutative left constant swaps places) and are not loaded when every use
folds; a compare whose only use is the next branch branches on its flags; a
jump into a block that only branches on its one parameter does that branch
itself (constant: straight to the chosen edge; compare: on its flags), and a
block every edge skips is lowered as unreachable. The encoder elides a jump
when only lone jumps to the target lie between, and scales 1/2/4/8-byte
element indices in the address instead of multiplying. MachineVerify now
also rejects a branch that tests neither an operand nor flags.

Receipt `bench/results/wasm-tier-omega-2026-11-15-scalar-select.json` (load
16.0/15.6): native Sieve 65.9 → 57.8 µs, Records 32.2 → 20.1 µs, Hash 38.9
→ 32.1 µs; zx engine Sieve 66.2 → 51.3, Records 29.2 → 23.1, Hash 40.4 → 31.3
(C 10.8, 8.9, 22.4). Sieve's inner loop is 12 instructions (C: 5). Measured
with fuel checks removed in a private build, fuel costs about 25% of Sieve and
22% of Records: the per-iteration `sub qword [rip+fuel], 1` is a store-to-load
chain. Next: keep a looping function's budget in a register (exact, synced
at calls, returns and traps), then the direct-pointer store sequence, store
immediates and loop-invariant address work in Hash.

### Fix 6, step 2 findings — fuel and trap layout (not landed)

A register step budget (r15 in looping x86-64 functions: loaded after the
prologue, stored before internal/host calls, returns and every trap,
reloaded after calls; patch kept outside the tree) gave no speedup alone on
Omega: Sieve 52/53 µs either way. The cost is not the memory chain but the
`jae` every inline check takes to skip its trap sequence: each loop pays two
taken branches (that and the back edge). Private experiment, 3×15 runs:

| Kernel | inline trap | register fuel + one out-of-line fuel stub | no fuel at all |
| --- | ---: | ---: | ---: |
| Sieve | 50.5–53.7 | 39.4–42.3 | 37.5–39.8 |
| Hash | 26.6–28.9 | 27.1–28.3 | 25.9–27.6 |
| Records | 17.9–19.2 | 17.3–18.9 | 16.8–17.3 |

Landed (step 2): looping x86-64 functions keep their step budget in r15 and
a loop header's fuel check falls through (`sub r15, n; jb stub`); the stub
opens the header block inside the check's own range, jumps enter past it,
and a predecessor that would fall into the header jumps over it, so trap
reports keep their instruction and line. The first shared-tree attempt made
Wurm's native SessionOpen trap with code 1 (a trap skip still sized for the
12-byte sequence) and was reverted before this version. The allocated
verifier no longer mistakes spill slot 11 for the r11 scratch register when
it tracks a parked cycle value. Private timing on Omega: Sieve 59.6 → 47.1
µs, Records 18.9 → 17.5 µs, Hash unchanged (C 12.2, 8.8, 22.5).

Landed (step 3, split records): a record of up to eight scalar fields that
is only built, changed and read by constant member and passed between
blocks becomes one virtual per field, so loop-carried headers and small
records live in registers and take no frame slot; the machine verifiers
no longer require a frame object for a stack value no operand or copy
names. Vectors does not move (56 → 61 µs privately at load 17, inside
noise): its per-element checked resolves dominate, which the manual-safety
lane turns off by default.

Landed (2026-11-16, unchecked default): stores of a constant take an
immediate, and jumps forward through blocks that only jump on. Measured at
load 22, Sieve, Hash, Records and Vectors are within noise of before. Sieve's
inner loop is now `cmp; jge; lea; mov byte [rdx], 1; add; jmp` (C: 4
instructions). What remains is structural: loop rotation (test at the
bottom, no jump back to the header), block layout (the return block sits
inside the outer loop), the element address folded into the store and load,
`cmp byte [mem], 0` for the flag test, and copy moves the allocator could
coalesce. The zero-initialized local array is still allocated, loaded and
reallocated (`allocate; load; allocate v`), three 20 KB passes on entry.

Landed: an unchecked element address whose only use is a scalar load or
store later in its block folds into that access (`movb $1, (%rcx,%rdi,1)`).
Load 8 on Omega, 3 A/B runs of 41 processes: Sieve 33 -> 29 us, Vectors
37 -> 26 us, Hash and Records unchanged. Sieve's inner loop is now `cmp;
jge; movb; add; jmp` (C: 4 instructions).

Landed: a scalar extract that reads a place inserts just wrote (looking
through inserts at the same or a different constant key and the extracts
its aggregates came from) is that value, with no load. Records' reloads in
the same block are gone; reads through a block parameter still load. The
gain is within noise, since the store-to-load forwarding was cheap. Next
for Records: block layout (forwarding jumps and dead trap stubs sit on the
hot path) and `shl` for the 32-byte element scale.

Landed: block layout and pass-through edges. Each function's blocks go
entry first, then the rest in order, then those that return, trap or are
unreachable. An edge into a block that only jumps on (its parameters used
by nothing else) goes straight to where it leads, so such blocks die and
sink. Records 17 -> 15 us; Sieve, Hash and Vectors unchanged. Moving
Sieve's return block alone made its common composite path take an extra
taken branch. The pass-through edges recovered it, but that path still
goes through an allocator edge block (`mov rsi, rcx; jmp`) because the
count lives in different registers on the two sides: copy coalescing is
next.

Copy coalescing (tried 2026-11-16): Sieve's outer-loop count parameter in
b9 already hints at the header count's register (rcx), its first incoming
source, but gets rsi, so the common composite path keeps a `mov rsi, rcx;
jmp` edge block and b9 a `mov rcx, rsi`. Preferring a loop-carried
parameter as the hint changed nothing. The block is register availability:
the copy at b9's end is both the parameter's last use and the header
count's definition at one position, so rcx reads as taken. The root cause is
that intervals have no lifetime holes. The header count's interval spans
[b1 start, b9 end] in linear order, so it holds rcx through b9, where its
old value is already dead (not in b9's live-in, no use in b9). Two designs,
both in regalloc.zi:
- Lifetime holes: build each root's ranges from the per-block live-in and
  live-out sets the allocator already computes, test free_until against
  ranges instead of [start, end], and let resolution move values at
  block boundaries. That is the general fix.
- Copy coalescing before ScanBank: merge a parameter with the parameter
  it is copied into (or from) when neither is live at the other's
  definitions (the block liveness sets decide), so both share one root
  and the copies become identities. That is narrower, and enough for
  loop-carried counters.
Tightening the hint check alone would let two intervals hold one register
and break spilling and splitting.

Landed (b): Coalesce merges a block parameter into the parameter an edge
copies it into when neither is live where the other is defined, sharing
one root interval. Sieve's composite path is now `jne` straight to the
increment block: 31 -> 24 us at load 13-16, Records 18 -> 15 with layout,
Hash and Vectors unchanged. A merged interval that gets split can leave a
slot holding the other value (Vectors' allocation tripped the allocated
verifier), so RegAllocAllocate allocates once more without coalescing
whenever the verifier rejects the result. Spill and split handling for
merged roots is still to do, so that the retry is never needed.

Loop rotation, the SSA pass: implemented on branch wip/loop-rotation
(cmd/compiler/opt/opt_rotate.zi, run by RotatePass after CfgPass). A header that
only charges fuel, names constants, compares and branches, with one
preheader and one latch, is entered once. The latch runs its test, and the
header's successors get parameters for its values, with uses below them
renamed. Sieve's inner loop becomes `movb; add; cmp; jl` (C's four
instructions). It is not on master because a controlled
A/B (today's zi2zx with and without the pass, the same zx2native) measured
Sieve 24 -> 29 us and Records 16 -> 18 us slower, with Hash and Vectors
neutral, although every rotated loop is shorter. Rotating main's loop
shifts Sieve's hot loops by 19 bytes, so aligning loop heads (16 or 32
bytes) is the first thing to try before landing it. With it on,
proven_pointer_cases also fails ("global and frame array accesses are
not all direct"): the shared index proofs must learn rotated loops (the
bound test now sits in the latch). It also needs its own case in
compiler_opt_cases.

Loop rotation cannot be done while lowering: the optimized LIR has dropped
the loop body's block parameters, so the body names the header's
parameters directly, and a test copied to the bottom would branch back
without updating them (tried 2026-11-16, made every kernel loop forever;
with the safe condition, header parameters used only by its own test and
edges, it never applies). It needs an SSA loop-rotation pass in the shared
LIR optimizer: give the body parameters, duplicate the header's test at the
latch and pass the next values, so Wasm and the engine gain too.

Remaining per kernel after that, from objdump of the current build:
- Sieve inner loop (12 instructions, C 5): the direct frame store goes
  `lea token; mov r9d, 1; mov r11d, tok; mov rsi, base; add rsi, r11; mov [rsi],
  r9b`. `mov byte [base + j], 1` needs PointerDirect to fold a proven element
  index into the address and Store to take an immediate value, both of which
  MachineVerify's CheckedMemory must then accept.
- Hash byte loop: the text token, a zero-index element, the global address
  and the 64-bit prime are recomputed every iteration (loop-invariant code
  motion), plus a dead count constant the proven element no longer uses.
- Records per particle (2026-11-17, 19 instructions; loop 19.5 µs against
  C 16.5 µs on Alpha, 1.18×): the frame base `lea` and `imul $0x20` index
  scale are recomputed every iteration (hoist the base, step a pointer or use
  `shl`), `dx`/`dy` loads are not folded into `add` (memory-operand ALU
  selection), and `y` is reloaded after the x-bounds join although its
  inserted value is still in a register. Pairing the x/y update into one SSE2
  add was measured neutral (19.48 against 19.50 µs) because both lanes return
  to general registers for the bounds compares, so it was removed. Receipts:
  `bench/results/records-pair-alpha-2026-11-17.json` and
  `records-pair-loop-alpha-2026-11-17.json`. The published native column
  times 32 calls per process and so includes about 5.4 µs per call of process
  startup (an empty native program takes 174 µs).

### Canonical SSA implementation and integration, 2026-11-16

Final canonical Omega integration includes the constructor fixes. With
learning and displays disabled and `HARMONY_BUILD_LOCAL=1`, the queued
`make -j4 all build/bin/native-load-test build/bin/check-runner` and
`make check-bootstrap` pass. `make check` executes all 281 local tests without
reuse in 165.0 seconds: 279 pass, and only `site_targets.sh` and
`site_pages.sh` fail because the publication lane's new receipt has not
arrived. After that lane supplies its artifacts, both tests pass locally with
`env -u DISPLAY -u WAYLAND_DISPLAY ZIRAN_LEARN=off HARMONY_BUILD_LOCAL=1 build-queue -- sh -c 'sh tests/site_pages.sh build/bin/ziran && sh tests/site_targets.sh build/bin/ziran'`.
Thus every retained test has a passing local result across the full run and
the two focused reruns; this is not a claim of one all-green full run.
All 3,409 guarded source files, HEAD, and seven compiler/library fingerprints
are identical before and after the full run. Optimizer, pointer proofs,
allocator, machine IR/ELF and native load/run tests pass together. The earlier
registry and Go-toolchain failures are resolved in this later environment.
The validation receipt retains both epochs and the exact follow-up command.
Independent review accepted SSA repair including exits, fuel/effect ordering,
limits, determinism, and owner-storage handling without a blocking finding.
Constructor bounds, work-budget and copy-then-modify findings now have fixes
and retained tests, accepted by this integration run. This covers that source
checkpoint; constructing eligible own returned records directly in the final
result destination remains with the constructor lane and needs a new stable
validation after implementation. The C-parity goal remains unmet.

The subsequent scope is Sieve outer-loop joins/layout, modular shared LICM
and induction-variable simplification. Vectors push/register work and SIMD
belong to separate lanes. The latest owner choice requires all future
benchmarks on physical Alpha, one at a time through its queue, with the
measured pushed commit retained; builds and tests stay on Omega. Historical
Omega measurements below retain their original policy and limitations.

The implementation in the current checkout is a separate pair of modules:
`opt_ssa.zi` plans live block arguments backwards from uses, stopping
at the defining header; `opt_rotate.zi` rebuilds those arguments and
uses, then replaces the unique latch jump with the header test. Direct uses
at normal and early exits get arguments too. The entry guard remains, Fuel
keeps its execution order and origin, and effect numbers are recomputed per
block. New transient tables are serialized before replacing LirReadOwner
storage. Unsupported tests, side entrances and multiple latches decline.
Nested loops are supported. The shared optimizer runs this after CFG cleanup,
then propagates copies and eliminates dead instructions. Engine and assembly
generation dependencies include both modules.

Retained tests are imported by the existing opt entry point:
`compiler_opt_ssa_cases.zi` tests SSA planning independently, and
`compiler_opt_rotate_cases.zi` tests zero/one/many iterations, nested loops,
early exits, branch polarity, swapped parameters, direct header uses, Fuel
limits and CFG guards. A rotated array fixture requires a retained bound for
the safe loop and a kept check for an overrun and a signed wrapping increment.
The integrated allocator repair is included in the local results below.

The range-proof regression is a genuine loss of precision: the rotated body
parameter widens before its latch comparison, and overflow-safe arithmetic
then loses both endpoints. The proof now tries finite thresholds from the
function's integer literals before infinity. Each widened interval still
encloses the incoming interval; crossing the threshold widens to infinity.
Arithmetic's overflow and wrap checks are unchanged. A source-only probe of
the same saved rotated array bundle restores all seven index proofs (five
before the repair). The complete independent SSA/rotation cases, including
the safe/overrun/wrap cases, pass with:
`env -u DISPLAY -u WAYLAND_DISPLAY ZIRAN_LEARN=off build-queue -- build/bin/ziran run --target=c --root tests --module-path cmd --entry compiler_opt_rotate_cases:OptRotateCases tests/compiler_opt_rotate_cases.zi`.
The later shared suite above validates this repair.

Earlier local validation, superseded by the integration result above:

- `env -u DISPLAY -u WAYLAND_DISPLAY ZIRAN_LEARN=off build-queue -- make check`:
  276/280. Optimizer and allocator suites pass. Rotation exposes a range-proof
  regression in proven_pointer_cases (two array accesses lose their direct
  proof). Other failures: explain registry mismatch, stale site pages, and
  zstd_go needing Go 1.25 while the local toolchain is 1.24.4. No tests skipped.
- `env -u DISPLAY -u WAYLAND_DISPLAY ZIRAN_LEARN=off build-queue -- make check-bootstrap`:
  passes; all retained bootstrap modules match.

Omega was explicitly selected by the coordinator for this comparison,
superseding the older Alpha benchmark preference for this task. Both full
six-kernel runs use learning off, 11 samples and the existing symmetric
inclusive 1.5xIQR policy, retaining raw samples, exclusions and artifact hashes:
`bench/results/wasm-tier-omega-2026-11-16-ssa-before.json` and
`bench/results/wasm-tier-omega-2026-11-16-ssa-after.json`.

| Kernel | Native before (us) | Native after (us) |
| --- | ---: | ---: |
| Sieve | 34.587 | 36.301 |
| Records | 18.666 | 25.013 |
| Hash | 31.693 | 31.165 |
| Vectors | 33.427 | 41.009 |

All measured checksums and output match. Load rose from about 15 to 26-34;
the after build includes merged spill repair as well as rotation. These runs
do not isolate a rotation speedup, and do not establish C parity. The proof
regression and remaining integration failures must be resolved before commit.

A later focused `make check CHECK_FILTER=opt` rebuild picked up
concurrent native-lowering changes. The expanded SSA/nested/Fuel fixtures pass,
but its existing source/saved bundle run is now rejected with
`assembly.gap.machine-unsupported` at FixtureCases (function 1, block 4,
instruction 119). This was reported to the machine-lowering owner; the prior
276/280 run is not final validation for that newer shared tree.

After the typed fold and alias-chain repair, the next full local
`env -u DISPLAY -u WAYLAND_DISPLAY ZIRAN_LEARN=off build-queue -- make check`
rebuild finishes at 269/281 (281 executed, zero reused). The optimizer suite
passes its structural rotation/SSA/Fuel cases and source/saved C, Go and bundle
runs; proven_pointer_cases passes the restored native/Wasm bounds proofs;
regalloc passes the merged float/vector and work-limit cases; machine_elf
passes hello's four-instruction assertion and the retained SampleAt alias case.
Eight broader native Undefined failures and one native parity failure remain:
expression, source_text, formatter, std_float_text, std_text_results,
std_json_document, lowered_exec, zx_windows_parity and zx_lowered_parity. These
were routed to the native-lowering owner. The other failures remain explain's
registry mismatch, stale site pages and the missing Go 1.25 toolchain. The
current feature set remains uncommitted; this is not a successful full suite.
The subsequent exact
`env -u DISPLAY -u WAYLAND_DISPLAY ZIRAN_LEARN=off build-queue -- make check-bootstrap`
passes for every retained module and the Darwin generated modules.

The next complete shared rebuild and full local `make check`, with the cached
split-field aliases normalized and `machine_fields` registered in
both assembly lists, finishes at **278/281** (281 executed, zero reused,
194.9 seconds). Every previous native Undefined/parity regression is resolved.
The shared optimizer, native/Wasm pointer proofs, allocator, machine IR/ELF and
native embedding suites pass together. Three outside blockers remain:
`explain.sh` has an emitted-code registry count mismatch; `site_pages.sh`
finds five stale generated pages; `zstd_go.sh` requires Go 1.25 while the local
toolchain is 1.24.4 with GOTOOLCHAIN=local. No tests were skipped. Final widget
regressions and the final Omega benchmark follow this run; this is not a claim
that the entire local suite passes or that native performance has C parity.

Final registered-source validation: the subsequent `make check-bootstrap`
passes every retained bootstrap and Darwin module. The fields review's added
nested lifetime and reversed-block tests pass, as do the rebuilt native-load
snapshot/changed-view/two-pointer cases. All three widget kernels complete
their 11-sample run. Those are follow-up results, not a replacement full suite.

The final exact kernel command is:
`env -u DISPLAY -u WAYLAND_DISPLAY ZIRAN_LEARN=off build-queue -- python3 bench/wasm_tier.py --samples 11 --label 'Omega integrated SSA rotation, proofs, spills, typed fold and fields; learning off' --output bench/results/wasm-tier-omega-2026-11-16-ssa-final.json`.
It succeeds for all six kernels, verifies every checksum/output, explicitly
selects the instruction engine, and retains all raw samples and symmetric
inclusive 1.5xIQR exclusions. The four requested kernels are:

| Kernel | Native baseline (us) | Final native (us) | Final C (us) | Native/C |
| --- | ---: | ---: | ---: | ---: |
| Sieve | 34.587 | 30.358 | 11.100 | 2.73 |
| Records | 18.666 | 21.484 | 8.722 | 2.46 |
| Hash | 31.693 | 31.668 | 22.506 | 1.41 |
| Vectors | 33.427 | 34.310 | 13.472 | 2.55 |

Final Omega load is 19.53-20.53 versus about 15 at baseline. The final build
includes SSA rotation, proof thresholds, merged spills, typed zero-index
fold/alias repair, immediate encoding and read-only aggregate fields. This is
a combined-source comparison, not an isolated rotation A/B. Sieve improves
12.2%; Records regresses 15.1%; Hash is nearly unchanged; Vectors regresses
2.6%. **The requested C gap is not closed 100%.** The existing native harness
also includes process startup amortized across 32 calls. Historical ZX rows
used Auto; final ZX rows explicitly select the engine. These do not change
the stated C/native sample policy.

`bench/results/ssa-omega-2026-11-16-validation.json` retains the full local
suite summary, selected results, command receipts, final bootstrap result,
source fingerprints and benchmark comparison. Compiler sources are unchanged
between assembly generation, suite completion and the final benchmark. No
commit, push, release or installation was performed by this task.

## Hello and compile time (2026-11-16, Omega)

Target: native hello in about 8-12 instructions and a few hundred bytes,
carrying no runtime it does not reach. Before: 8,352 bytes, 213
instructions in 814 bytes of text, two page-aligned LOADs with 300 MB of
RW memory. Main had a stack check, a fuel check and a full checked
resolve of the constant string. Write_all went through the buffered path
(TCGETS probe, 8 KB copy, newline scan, flush), and the integer and bool
formatters were carried unused. The retained hello size test (text under
200 bytes) went away with the old direct backend in 931fed4c, so nothing
caught the regression.

Landed: the ELF writer emits each data piece, the trap stub and each
console routine only when referenced. An unbounded executable (the
default) has no fuel checks, and only functions that call Ziran code or
the host check the stack. A program whose one console call runs once (in
an acyclic entry nothing else calls) writes directly. Text follows the
headers, data follows the text a page higher, and an image with nothing
writable has one LOAD. Hello: 576 bytes. machine_elf.sh now fails above
640 bytes or with the bool formatter present.

Done with the unchecked default: hello is 254 bytes in one LOAD, with
_start (4 instructions) and a frameless main (6) ending in a tail jump to
the write loop (14 with its partial-write, EINTR and failure handling).
A call its function returns at once is a tail jump, and a function with
no stack objects, no trap-capable instruction and no call but such a
tail call has no frame. Frames stay wherever a trap or call could reach
the loader's C handlers, which need the ABI's 16-byte alignment. An
unchecked executable checks its stack only for frames larger than the
slack (so it cannot step past the guard page). Loaded code always checks,
since an overflow there would take down its host. machine_elf.sh fails
above 320 bytes. Left: main still materializes its zero index (`xor ecx,
ecx; lea rsi, [rax+rcx]`); folding constant element indices into the
address would make it 4.

Compile time: MachineVerify's FuelFacts and CallsAndRelocations, the
allocated verifier's call check and x86 BuildMachineImage's ImageOperand
each rescanned every relocation per instruction, call or reference. Now
one pass each: the 28.7 MB unicode_conformance bundle compiles natively
in 7.4 s instead of 81 s. AArch64 and ARMv7 ImageOperand still have the
quadratic loop; reported to their lanes.

## Status: fix 2 for Vectors (2026-11-15, Omega)

Implemented in the new `cmd/compiler/targets/x86_64/x86_runtime.zi` (the ELF's runtime
routines, emitted with the x86 encoder; the resize part of the old byte blob
is gone), `cmd/compiler/objects/machine_elf.zi` (layout: the routines a program calls,
the heap state after the frame arena) and `cmd/compiler/targets/x86_64/x86_64.zi`
(`PointerResolve`).

- Resize: blocks carry a 32-byte header (total, free-list link, count,
  element size). Totals up to 1 MiB are power-of-two classes carved from
  2 MiB chunks and recycled through one free list per class; a block that
  keeps its class stays in place. Larger blocks are their own mappings and
  grow or shrink with `mremap`. Bytes past the kept elements read zero: chunk
  and mapping bytes are fresh, recycled ones are cleared (`New(T)` relies on
  it). Refusal (overflow, no memory) still leaves the old block live, and the
  slot sequence in `Resize`/`ResizeSlots` is unchanged, so every successful
  resize retires the old token even when the address stays.
- Resolve: the slot bound check is gone (the ELF and the in-process loader map
  all `MachinePointerCapacity + 1` entries and `CreateSlot` never makes the
  last one live); version, liveness and writability are one xor and test.
  This also speeds the zx engine, which runs the same code.

Receipts: `bench/results/wasm-tier-omega-2026-11-15-speed-before.json` (HEAD
c9b088cb, load 8.94/12.03) and `...-speed-vectors.json` (this change, load
8.83/11.70), 11 samples on Omega. µs per call:

| Vectors | C | zx engine | native | Wasm |
| --- | ---: | ---: | ---: | ---: |
| before | 13.14 | 81.43 | 379.87 | 27.71 |
| after | 13.72 | 64.46 | 69.27 | 28.64 |

Startup-free (1024 calls per process) the kernel went from 353 to 58 µs. The
1.5× C target is not met. SIGPROF samples of the 58 µs build: 49% push loop,
37% sum loop, 12% resize and the runtime. Per element the push path still runs
about 55 instructions against C's five: the checked resolve of the element
address (19), two `cmp; setcc; movzx; test; jcc` compare materializations
(fix 6, the records-aggregate lane), the index check `count < count + 1`, the
Vec header kept in its frame slot (load data and count, store count back) and
the fuel decrement. The sum loop resolves every element too. What remains in
this lane's reach: resolving a loop-invariant vector view once before a loop
with no call or resize (needs a verifier-visible view instruction) and
dropping fuel sites when an ELF's budget is unbounded (measured 1-12% per
kernel by patching them out).

## Status: fix 4 for Printing (2026-11-15, Omega)

`cmd/compiler/targets/x86_64/x86_runtime.zi` now also emits the console: `write_all`, the
integer and bool formatters, `stdout_bytes` for the float formatter (the one
blob left, minus its private write loop) and `Exit`, which `_start` and the
trap stub both jump to. Standard output collects in an 8 KiB buffer, written
when full, after each line when it is a terminal (one `TCGETS` on the first
write), before any write to another descriptor, before a trap's exit and at
exit. A failed write still exits 125 without flushing again. 100 lines are one
write; `tests/print.sh` checks the bytes, an injected EINTR and short write,
the write count, terminal output and output before a trap.

Receipt `bench/results/wasm-tier-omega-2026-11-15-speed-after.json` (this
change on top of fix 2, load 8.53/11.55), µs per call:

| Printing | C | zx engine | native | Wasm |
| --- | ---: | ---: | ---: | ---: |
| before | 3.86 | 24.38 | 41.72 | 2.89 |
| after | 4.35 | 25.39 | 4.52 | 2.67 |

Startup-free the kernel is 1.57 µs (34 before), 2.5× faster than C. The bench
row includes the native process start its Calls row shows (3.9-5.5 µs per
call over 32 calls), which is why native and C meet there. The zx engine is
unchanged: its prints already reach libc's buffered stdout, and its cost is
one generic host call per fragment in `cmd/zir/zir_host_native.c`
(`NativeHostInvoke` allocates the argument array, then `snprintf` and
`fputs`), which belongs to the loader lane.

## Document verification and publication

Only this document is in scope for writes. Static inspection used receipt hash
comparison, readelf/nm, bounded objdump output and the named source functions;
no compiler rebuild or new timing result is claimed. SIGPROF diagnostic sampling completed as recorded above; four kernels remain
below timer resolution. No compiler change needs a compiler regression suite
for this document. The coordinator accepted the completed analysis and requested publication of
only this document using a private index; preserve the shared checkout and index.


Local document validation ran through `build-queue -- python3 -` and passed:
six ELF hashes and six native/C ratios match the Alpha receipt, Vectors sample
categories sum to 62, ranked contracts and Markdown fences are complete, and
`git diff --check -- plans/2026-11-15-native-speed.md` reports no whitespace
errors. The first validation assertion compared `.56` against the string
`0.56`; numeric comparison corrected that validation-only formatting mismatch.
No compiler or runtime test suite was rerun for this analysis-only change.

## Reproduce the diagnostic sampler

From the canonical Ziran checkout, using the hash-matching existing artifacts:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY build-queue -- python3 -u - <<'PY'
import ctypes as C,os,signal,struct,sys,zipfile,io,collections,time,json,hashlib
lib=C.CDLL(None,use_errno=True);lib.ptrace.restype=C.c_long
class Reg(C.Structure):_fields_=[(n,C.c_ulonglong) for n in 'r15 r14 r13 r12 rbp rbx r11 r10 r9 r8 rax rcx rdx rsi rdi orig_rax rip cs eflags rsp ss fs_base gs_base ds es fs gs'.split()]
def pt(req,pid,a=0,d=0):
 r=lib.ptrace(req,pid,C.c_void_p(a),C.cast(d,C.c_void_p) if not isinstance(d,int) else C.c_void_p(d))
 if r==-1 and C.get_errno():raise OSError(C.get_errno(),str(req))
 return r

print('HOST',os.uname().nodename,'VIRT',os.popen('systemd-detect-virt').read().strip(),'LOAD',open('/proc/loadavg').read().strip(),flush=True)
for name in ['Records','Vectors','Sieve','Hash','Calls','Printing']:
 data=open('build/wasm-tier/'+name+'.native','rb').read();fd=os.memfd_create(name,0);os.write(fd,data); os.fchmod(fd,0o700)
 hist=collections.Counter(); exits=collections.Counter();start=time.monotonic();runs=0
 while sum(hist.values())<150 and runs<30:
  pid=os.fork()
  if pid==0:
   out=os.open('/dev/null',os.O_WRONLY);os.dup2(out,1);os.dup2(out,2);pt(0,0);os.execv('/proc/self/fd/'+str(fd),[name])
  os.waitpid(pid,0);r=Reg();pt(12,pid,0,C.byref(r));saved=bytes(r);rip=r.rip
  C.set_errno(0);old=pt(1,pid,rip)
  pt(4,pid,rip,(old & ~65535)|0x050f)
  timer=r.rsp-128
  for i,val in enumerate([0,1000,0,1000]):pt(5,pid,timer+i*8,val)
  r.rax=38;r.rdi=2;r.rsi=timer;pt(13,pid,0,C.byref(r));pt(9,pid);os.waitpid(pid,0)
  after=Reg();pt(12,pid,0,C.byref(after))
  if after.rax!=0:raise RuntimeError('setitimer '+str(after.rax))
  pt(4,pid,rip,old);r=Reg.from_buffer_copy(saved);pt(13,pid,0,C.byref(r));pt(7,pid)
  while True:
   _,status=os.waitpid(pid,0)
   if os.WIFEXITED(status):exits[os.WEXITSTATUS(status)]+=1;break
   if os.WIFSIGNALED(status):raise RuntimeError('signal '+str(os.WTERMSIG(status)))
   sig=os.WSTOPSIG(status)
   if sig==signal.SIGPROF:
    r=Reg();pt(12,pid,0,C.byref(r));hist[r.rip]+=1;pt(7,pid)
   else:pt(7,pid,0,sig)
  runs+=1
 print(json.dumps(dict(kernel=name,sha256=hashlib.sha256(data).hexdigest(),runs=runs,exits=dict(exits),samples=sum(hist.values()),seconds=round(time.monotonic()-start,2),ips={hex(k):v for k,v in hist.items()})),flush=True)
 os.close(fd)
print('LOAD_END',open('/proc/loadavg').read().strip(),flush=True)
PY
```

## Nested aggregate construction (constructor lane)

Implemented:
`cmd/compiler/machine/machine_aggregate.zi` plans, per class of aggregate values that
lives in one block with exactly one use outside it, whether the class's frame
object can lie inside its parent's: as an operand of an aggregate build, as
the value of an insert that updates its source in place, or inserted through a
changed view at a constant offset, provided nothing between its first
definition and that use touches the parent's storage and nothing defines or
uses the class after it. `MachineStackObject.placed_in/placed_at` carry the
result, the frame layout gives such an object no space of its own, both
verifiers check it lies inside a parent with a home, and x86-64 `CopyMemory`
emits nothing for a copy onto the same memory. A second pass skips an
aggregate build whose members are all replaced by constant-member in-place
inserts before it is read. The optimizer folds f64/f32 conversions and float
negations of constants to the hardware's patterns; NaNs stay.

Measured on a repro shaped like Kryon's `DefaultShadows` (nested records and
arrays of `float32` records built by literals and indexed replacement), code
size 1759 bytes with the hello fold, 947 with placement and the skipped
builds, 661 with folded constants, through `ziran bundle` (which optimizes).
Retained tests: `tests/machine_place_cases.zi` (planner cases on hand-built
LIR with frame verification, budget accounting and malformed placements),
the nested-record program in `tests/machine_elf.sh`, and
`tests/compiler_opt_float_cases.zi` (28 conversion/negation vectors).

Result-memory construction (second phase): when every `return` of a function
gives the same class of aggregate value, `ChooseResult` in the planner makes
that class (and so every member class placed in it) lie in the caller's
result memory. The hidden result address belongs to the callee alone while it
runs (callers pass a frame object of their own, or a host buffer), so the
object can be that memory. x86-64 keeps the address in `r14`
(`MachineAbiResultPointerRegister`), set from `rax` in the prologue next to the
existing store of the hidden address, saved in the frame like any callee-saved
register and removed from the allocatable mask for that function
(`MachineFunction.result_register`); `StackMemory` turns an object placed in
the `ResultAddress` object into `[r14 + placed_at]` and `Return` copies
nothing for it. Declined: a returned parameter or a class holding one (the
incoming object is the caller's argument), two different classes returned on
different paths (copied, as before), anything but a plain aggregate operand.

Open: a constant member still goes through a register (`mov r11d, imm32;
movd xmm0, r11d; movss [m], xmm0`) where `mov dword [m], imm32` would do;
members built across blocks (a select's value) or inserted through a dynamic
index are not placed; placement and result construction are x86-64 only
(views are), so aarch64 and armv7 keep their copies.

### Shared loop motion, induction and layout follow-up, 2026-11-16

The follow-up implementation is present in the canonical checkout and has
passed the guarded shared compiler integration. `opt_loop.zi` recognizes
reachable natural loops with one dominated latch and one unconditional
preheader, rejecting side entrances, multiple latches and unreachable members.
`opt_licm.zi` hoists dependency-ordered, total scalar integer and
boolean expressions to that preheader. It declines loads, calls, allocation,
fuel, division, shifts and pointer-derived addresses. Moving only total pure
operations preserves zero-trip behavior, traps and fuel ordering.

`opt_induction.zi` replaces eligible invariant-scaled integer
recurrences with a carried product, an initial product and a scaled step.
Arithmetic keeps the original modular integer width; direct exit uses retain
their SSA names until copy propagation. Variant steps, unsupported CFGs and
cheap constant scales decline. `opt_layout.zi` puts short static
continuations together, remapping block targets and function entries while
preserving instructions, parameters, effects, origins and branch polarity.
This is an unmeasured static heuristic, not profile feedback.

The shared optimizer runs LICM and induction before rotation, propagates their
copies, then lays out blocks before dead-code cleanup and compaction. Both
engine and assembly generation lists include the modules. Each pass builds
transient tables and serializes them before replacing borrowed owner storage.
Own retained Ziran cases are imported by the existing opt entry point.
Focused local tests pass for zero/one/many iterations, early exits, signed and
unsigned 8/64-bit wraparound, reversed block storage, fuel exhaustion,
idempotence, work limits and unsupported shapes. The induction cases also run
the combined optimizer pipeline. The final pinned Omega gate rebuilds the
canonical tools, executes all 282 retained local tests without reuse, and
compares bootstrap output including Darwin. All compiler tests pass: 281/282
tests pass in 331.0 seconds; the sole failure is stale site pages
(modules.html and packages/webp.html). Bootstrap matches. All existing compiler
and compiler-test inputs and seven compiler/library binaries stay unchanged.
The global source guard fails because the site library generator changed and
two unrelated foreign-record fixtures appeared during the run; those changes
are excluded from the compiler checkpoint. The prior fully guarded 280/282
run is also retained. The site failure remains with its owning lane; this is
not an all-green full-suite or clean-commit validation claim.

That checkpoint also includes the final short-circuit Select binding repair
and its regenerated bootstrap C seed: the yes edge now preserves bindings
after evaluating the selected expression. Retained cases cover executed and
skipped &&/||, conditional branches, repeated joins, record mutation and Vec
reserve. Focused parity passes C, interpreter (with zero live heap blocks),
bundle, native ELF and deterministic Wasm. The native JSON scan regression
also passes C, ELF and PE/Wine after the vector emitter omits its invalid
zero-count byte-lane shift; declined encoder forms now return a diagnostic
instead of success with an empty image. New loop passes, the closed scalar
allocator repair and returned-record construction pass together in the
canonical gate. No new Alpha timing or C-parity result is claimed for these
passes. The tracked validation receipt records exact commands and limits.

## SSE2 loop vectorization (in progress)

`vectorize.zi` analyzes the pushed block-argument SSA and rotated
counted loops. Native lowering emits a `VectorLoop` prefix before the original
entry comparison; the original loop runs the remaining scalar iterations. The
prefix retains at least one scalar iteration so existing exit values remain
defined. It handles contiguous unit-stride integer reductions and slice
fills/copies/maps, with runtime overlap guards for stores. Checked and finite
fuel programs retain scalar loops. Integer arithmetic keeps wrapping lane
semantics; floating sums retain their original order.

The encoder uses baseline SSE2, with no AVX2 requirement. The pass and native
form are separate modules from the x86 encoder. Remaining implementation work
includes min/max recognition and direct fixed-array forms; their scalar
fallback is intentional until those forms have their own correctness coverage.

Focused validation passes: lengths 0–67, deterministic random signed/unsigned
8/16/32/64-bit values, scalar tails, overlapping copies, exact in-place maps,
float32/64 element maps and ordered floating sums against the C target. The
focused test also rejects malformed vector forms and checks scalar fallback
under `--checks`. Full retained parity, `make check`, and `make check-bootstrap`
run on Omega through the build queue. After resolving stale generated guide
pages and a changelog version mismatch, the final shared run passed 284/284
local tests and bootstrap validation matched.

Physical Alpha diagnosis found that standalone constant hoisting, rather than
the SSE2 prefix, caused the Vectors regression. LICM now retains cheap values
at their uses unless a useful invariant expression needs them. The retained
growth-loop regression falls from 53 spill/reload events to 6. A fresh-source,
interleaved comparison reduces Vectors from 85.823 to 42.497 µs, also below the
older 56.438 µs executable; Sieve, Records and Hash show no material slowdown.
See `bench/results/vector-profitability-alpha-2026-11-16.md` for controls,
methodology and raw sample links. Remaining min/max and direct-array coverage
above is unchanged by this register-pressure fix.

AArch64 NEON is a follow-up: reuse the counted-loop plan and scalar epilogue,
add a NEON form/encoder, and run the same differential fixtures on AArch64.
It is outside this SSE2 change.

## Fib and mandelbrot against gcc -O2, instruction by instruction (2026-11-17)

Alpha, standard diagnostic at fa65a3fb, C / in-process ZX native: fib(35)
18.5 / 55.5 ms, mandelbrot(1000) 71.2 / 116.2 ms. Code read from a
`zx2native` ELF of `bench/standard/kernels.zi` (inputs from a global so
nothing folds) at e6f45f0d, against `gcc -O2` of `reference.c` (GCC 14 on
Omega; Alpha has GCC 15, same shape). The in-process runner compiles with
fuel on (`MachineBuild`: `options.fuel = !emit_executable || ...`), so its
code also carries the step checks listed below.

### Fib

GCC: no recursion on the second call at all. `Fib(n-1) + Fib(n-2)` becomes
an accumulator loop (`acc += Fib(n-1); n -= 2` until `n < 2`, then
`acc + n`), and the remaining call is unrolled about five levels deep, so
C makes a small fraction of Ziran's ~30 million calls. That is most of
the 3× gap.

Ziran, per call (unfueled ELF; in-process adds the fuel line):

```
cmp $2,%rdi ; jge L1 ; mov %rdi,%rax ; ret        early base case, good
L1: push %rbp ; mov %rsp,%rbp ; sub $0x10,%rsp    frame pointer + frame
    mov %rbx,-8(%rbp) ; mov %r12,-0x10(%rbp)      callee-saved by mov
    [in-process: subq $1,fuel(%rip) ; jb trap]    memory RMW step check
    cmp $2,%rdi ; jge L3                           base test again
    ...base return path...
L3: mov %rdi,%rbx ; jmp L2                         second taken branch
L2: lea -1(%rbx),%rax ; mov %rax,%rdi              lea straight to rdi
    call Fib ; mov %rax,%r12
    sub $2,%rbx ; mov %rbx,%rdi ; call Fib         lea -2(%rbx),%rdi
    add %r12,%rax
    mov -8(%rbp),%rbx ; mov -0x10(%rbp),%r12 ; leave ; ret
```

Redundancies C skips, ranked:
1. The second recursive call (no accumulator/tail transformation): about
   half of all calls.
2. In-process: a fuel decrement of a memory word per call, and fuel
   disables the early base-case return, so every base case builds a frame.
3. The `n < 2` test runs twice on the recursive path after the early return
   was cloned; the recursive block sits after the return block, so the path
   takes `jge` and then `jmp` back.
4. Frame pointer setup and `leave` in a function with no stack objects;
   callee-saved registers stored with `mov` into the frame.
5. Argument copies: `lea` into a temporary then `mov` to `%rdi`.

### Mandelbrot inner loop

GCC (14 instructions, one taken branch, all values in registers, 4.0 kept
in `%xmm7`, the 50-iteration bound counted down):

```
addsd %xmm0,%xmm0 ; subsd %xmm3,%xmm2 ; mulsd %xmm0,%xmm1 ; addsd %xmm5,%xmm2
movapd %xmm2,%xmm0 ; mulsd %xmm2,%xmm2 ; addsd %xmm6,%xmm1 ; movapd %xmm1,%xmm3
mulsd %xmm1,%xmm3 ; movapd %xmm2,%xmm4 ; addsd %xmm3,%xmm4
sub $1,%rax ; je out ; comisd %xmm4,%xmm7 ; jae top
```

Ziran (unfueled; 27 instructions, three taken branches per iteration):

```
H:  movsd %xmm1,%xmm6 ; addsd %xmm0,%xmm6          tr+ti
    movabs $4.0,%r11 ; movq %r11,%xmm7             constant rebuilt each time
    ucomisd %xmm6,%xmm7 ; jae B                    taken into the body
B:  movabs $2.0,%r11 ; movq %r11,%xmm6             constant rebuilt each time
    mulsd %xmm2,%xmm6 ; mulsd %xmm3,%xmm6          2.0*zr*zi (GCC: zr+zr)
    addsd %xmm5,%xmm6 ; subsd %xmm0,%xmm1 ; addsd %xmm4,%xmm1
    movsd %xmm1,%xmm0 ; mulsd %xmm1,%xmm0 ; movsd %xmm6,%xmm2 ; mulsd %xmm6,%xmm2
    add $1,%rbx ; cmp $0x32,%rbx ; jl E            taken to the edge block
E:  movsd %xmm6,%xmm3 ; movsd %xmm2,%xmm15 ; movsd %xmm1,%xmm2
    movsd %xmm0,%xmm1 ; movsd %xmm15,%xmm0 ; jmp H  five copies, one swap
```

Redundancies C skips, ranked:
1. Loop-carried values are not coalesced: five `movsd` at the back edge,
   including a swap through `%xmm15`, in a separate block reached by a
   taken branch.
2. Float constants 4.0 and 2.0 are rebuilt from a GPR inside the loop
   (`movabs` + `movq`, four instructions per iteration) while eight XMM
   registers are free.
3. Layout: the header test jumps forward into the body and the latch jumps
   to the edge block, then back: three taken branches against one.
4. `x*2.0` is a multiply by a loaded constant; `x+x` is exact and needs
   no constant.
5. In-process: the step check per iteration (`sub $1,%r15 ; jb`) and, with
   fuel on, no loop vectorization anywhere.

### Order of work and status

1. Fib 1, done: `opt_accumulate.zi` turns `F(a) + F(b)` into an
   accumulator loop (functions with a base case only, so runaway recursion
   keeps its stack trap). Alpha standard-ab, 5 shuffled rounds, C / before /
   after µs: fib 18,779 / 54,539 / 44,612 (-18%); the other ten workloads
   within noise. Calls halve, but the loop still has a back-edge copy
   (`mov %rax,%r12` in its own block, two jumps), the base case now always
   builds a frame, and GCC also unrolls the remaining recursion.
2. Mandelbrot 2 and 4: `x*2.0` is `x+x` (kept). Hoisting float constants
   out of call-free loops (96ce8d50) removed the in-loop rebuilds but was
   reverted: Alpha, C / before / with it µs, spectral-norm 10,457 / 20,924 /
   33,951, mandelbrot 69,062 / 110,890 / 139,693, n-body 29,940 / 62,720 /
   67,040. The cause is not isolated yet; a retry should hoist only into
   the innermost loop's preheader and check register pressure first.
   Back-edge hint (512ddb2e): fib 43,233 -> 40,629 µs (C 16,134).
3. Next: back-edge copies (mandelbrot's five `movsd` with a swap, fib's
   accumulator copy): coalesce a loop-carried value's new definition with
   its block parameter's register when the old value dies there.
4. Then layout (one taken branch per iteration), the in-process step checks
   for unbounded runs, and the fib frame items.

Step-check cost (diagnostic, Alpha, `zx2native` ELF with and without
`--fuel`, same compiler, whole process, alternating runs on one core with a
training worker running elsewhere): fib +12%, spectral-norm +16%,
quicksort +10%, mandelbrot, n-body and matmul within noise. In-process code
is always compiled with fuel (`MachineBuild`: `!emit_executable`), and fuel
also turns the loop vectorizer off. An instance opened with no step limit
that never calls `BundleInstanceLimitSteps` could use code without step
checks, like `zx2wasm --unbounded`; that needs an explicit option in
`BundleInstanceOptions`, a fuel bit in the native code cache keys, and the
standard host asking for it, so the methodology changes with it.

Also seen: n-body's per-body loop copies whole 56-byte body records through
`%r11` and the frame, seven 8-byte move pairs per copy, several copies per
iteration (records/aggregate lowering, not register allocation).

## k-nucleotide 128 KiB initialization trace (2026-11-29)

The benchmark source remains unchanged. The whole-array copies originate at
`counts: [16384]s64`, before the population loop, rather than at the later
`for count: counts` digest loop. Source origin `o21` identifies line 20 of
`bench/standard/workloads_text.zi`.

Previously, `zir_lower::Sequence` initialized the declaration with
`Zero`, which used `ZeroSlot` to read an entry-block zero template. It then
called `PromoteBinding` because the array exceeds `ASSEMBLY_VALUE_BYTES`:

```text
entry: allocate zero template
b14:   load the complete template
       allocate initialized from that value
```

Native lowering copied the 128 KiB template into an aggregate temporary and
then into the binding's allocation. Wasm's unchecked `PlanLoadViews` can read
the load in place, but `LowerAllocate` still copies the initializer into the
binding's storage. Checked builds retain the load's snapshot too. The
population and digest loops both use the binding's second allocation. The
previous attribution of that second allocation to the for-each view was wrong.

The candidate declaration change emits a fresh zero-operand `Allocate` at the
declaration when an uninitialized local needs storage. Initialized declarations
keep their value conversion and promotion, including aggregate snapshots. Each
execution of a loop-local declaration still allocates and zeroes its storage.
The declaration change landed with the shared API lane's
`zir_lower.zi` change in `9f876be5`, retained by `52aa4063`.

A private `work/native-speed` build shows one `allocate` in KNucleotide's LIR,
at `b14 i8`, with no whole-array load. Native ELF has one 128 KiB zero loop at
`0x40022b`–`0x40023e`, with no template or array-copy loop. Decoding the Wasm
KNucleotide body finds one `memory.fill` of 131,072 bytes and zero
`memory.copy` instructions, with checks both disabled and enabled. Its body is
1,456 bytes unchecked and 1,527 bytes checked. These are structural diagnostics
on Omega, not speed measurements.

Local parity agrees across generated C, generated Go, the instruction engine,
native instances, native ELF and Wasm, with ZX checks off and on:

- KNucleotide(1000000): `880537527`.
- A temporary loop-local `[1024]s64` fixture checks every initial element,
  by-value calls with an aliasing write, independent array snapshots and an
  addressed record reset on each of eight passes: `fresh zero storage 148`.
- Existing `tests/spec/zx_lowered_aggregates.zi`, including recursive alias
  snapshots (`446 34`) and float call fields (`7544.75`), agrees throughout.

Alpha speed measurement remains open after integration; no benchmark source
was changed and no new retained test was added.

## Print-heavy examples: entry arena profile (2026-11-29)

The unchanged `examples/arrays.zi` and `examples/loops.zi` were sampled with the
existing SIGPROF ptrace sampler and the in-process native host adapter. The
private outputs are under `work/native-speed-profile`. `nm` and `addr2line`
identify the host symbols and libc mappings; Omega supplied diagnostic samples
only, with no benchmark timing claim.

| Example | Total samples | mmap | munmap | Mapping share |
| --- | ---: | ---: | ---: | ---: |
| arrays | 85 | 22 | 35 | 67% |
| loops | 77 | 20 | 30 | 65% |

The original `bootstrap/runtime/zir_host_native.c::native_call` reserved a
256 MiB frame arena before every outermost entry and released it on return.
Repeated warm entries therefore paid two mapping syscalls per run. The saved
runtime change retains that sparse reservation on 64-bit hosts and releases it
on 32-bit hosts, preserving their address-space protection. Every outermost
entry resets the active arena header; return clears it, and instance close
releases the mapping. Checked pointer generations and lifetime retirement stay
active.

Re-sampling the unchanged examples with the same SIGPROF sampler and host
adapter finds no `mmap` or `munmap` sample: arrays has 77 samples, loops 73.
`NativeHostInvoke`, runtime services and console formatting now dominate the
attributed samples. This diagnoses the removed mapping cost; it is not a
physical-Alpha timing comparison or proof that all output costs are resolved.

Eight checked instances retain 2 GiB of virtual arena space after running, with
a measured resident-memory increase of 40 KiB. Closing them releases the
mappings. Existing `native_instance_cases.zi` passes after its idle-instance
address-space allowance accounts for the pointer-width policy. Its 224 MiB
pressure case, nested A-to-B-to-A calls, heap reuse and stale/derived pointer
checks remain. The existing encoder byte checks also pass with their fixture
explicitly selecting the executable layout, including natural record padding.
The runtime and encoder changes landed in the shared API lane's `52aa4063`
commit. Physical-Alpha measurement remains open.

## Foreign-thread callback contexts (2026-11-29)

The native callback bridge now enters a C trap frame before calling generated
code. Each calling pthread gets its own active-entry chain, frame arena, stack
limit, fuel cache, typed-host state and console buffer. Generated x86-64 code
reads the active runtime prefix through TLS. Globals, heap ownership and the
checked pointer table stay shared by the instance; synchronization covers
allocator and pointer-slot metadata operations, not callback execution.
Runtime ABI revision 2 separates these images from the earlier runtime layout.

A temporary probe runs the main entry and two foreign pthread callbacks
concurrently. Every thread checks a fresh 32 KiB local array and repeatedly
allocates/frees a Vec, with rendezvous at each of 32 stages; serializing whole
callbacks would time out. Plain and checked native runs both produce
`528 32528 64528`. Additional temporary probes verify overflow integer and
floating arguments, a 24-byte record argument/result, repeated callbacks after
the main entry returns, and a foreign-thread divide-by-zero trap attributed to
`Late`. The trapping instance rejects subsequent entries.

The first bounded concurrent probe completed 12,583 steps against a shared
6,000-step allowance. Callback-capable images now atomically debit one shared
allowance as well as maintaining their per-thread cache. The same plain and
checked probe stops at 6,000 and completes at 100,000. Inline-assembly metering
uses the TLS prefix and shared allowance too; a finite callback loop completes
and an infinite native template stops at 100 steps. These are local correctness
checks. No new retained test or Alpha speed result is claimed.
