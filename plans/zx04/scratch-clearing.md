# Bounded scratch clearing in ZX04

On 16 December 2026, the unchanged Base64 guest ran with a median of
**364.669 ms instead of 429.154 ms**, a **15.0% reduction**. The candidate won
all four alternating pairs. This is a targeted diagnostic; it does not update
the full cleverWASM score or demonstrate performance parity. Raw times,
artifact hashes, entry counts and heap observations are in
[scratch-clearing.json](scratch-clearing.json).

## Implementation

The decoder previously cleared the full possible scratch suffix at every
scope exit. It now records each block's scratch peak, including parallel-copy
snapshots, and propagates the largest possibly occupied suffix through the
control-flow graph until stable. Scope exits kill the suffix after retained
parameters. The final CLEAR range covers every potentially retained value,
including values left by a longer predecessor or earlier loop iteration.

The bounded worklist reuses decoder storage. Entry values, shared definitions
and promoted cells retain their existing treatment. This changes decoded
operations rather than the portable wire format; the input image bytes stay
identical. It applies to the shared decoder without a workload-specific rule.

In the Base64 LLVM input, the sum of static cleared slot counts fell from
19,020 to 5,308. These are emitted range lengths, not executed instruction
counts. The separate allocating C99 fixture fell from 9,888 to 706 slots.

## Correctness and measurement

- A temporary model checked the actual helper against an independent sparse
  occupied-slot oracle on 24,000 cyclic and branching graphs, covering
  262,193 scope exits.
- Existing wide-local and wide-return examples matched their host C reference
  outputs under both compiler images and both portable runners: eight cells.
  That job later stopped at an obsolete historical Base64 hash; it was not a
  fully passing job. The current image was independently verified afterward.
- A C99 fixture with wide and short scopes, rotating object roots and callbacks
  returned `[55067146, 3, 7, 11, 1370]` in all four portable combinations and
  both native variants. Each allocated 308,633 objects and collected 92 times.
- Native Base64 validated all returned checksums. Both variants entered 18
  compiled bodies, with 284 compiled entries and zero interpreted entries in
  the separate profile pass. Native GC entered five bodies, with 24,746
  compiled entries and zero interpreted entries.
- Timing used CPU 31, four alternating control/candidate pairs, three warmup
  calls and five measured calls per process. Both variants used the same
  frozen runner and shared preprocessed C bridge. Correctness/profile passes
  were separate from timing. Median values pool the 20 measured calls per
  variant. Peak child RSS was 212,252 KiB.

The compiler captures compared 549 source files; only `src/zx/read03.h`
differed. They include concurrent uncommitted changes, so their recorded Git
base revision alone does not reconstruct the captured compilers. The receipt
records both executable hashes, capture-manifest hashes, the changed source
hashes and generated native artifact hashes. Raw capture artifacts remain in
`/tmp/zx04-clear-ranges-20261216` while the combined campaign consumes them.

The same 65 paired cleverWASM workloads still need a fresh combined campaign
before this improvement can change the published aggregate. Android and other
native targets require their own verification.
