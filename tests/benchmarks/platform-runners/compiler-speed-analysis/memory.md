# Compiler memory attribution

The owner prioritizes lower compiler memory while improving compilation speed;
1.5× full fresh compilation is sufficient. The counter-column optimization's
86.1% sparse synthetic heap reduction did not establish app RSS savings.
Historical real-app counter controls remain about 574 MiB for Breeze and
310 MiB for Practice. These new diagnostics identify retained arena storage
and process memory at boundaries; they are not speedup measurements.

## Method and bounds

`memory-agent.py` runs inside batch GDB against the existing Linux x86-64 PIE
compiler. At out-of-line `source_free` entry it reads only the arena list head
and three allocation-header fields: next, used and capacity. It retains counts,
byte totals and caller symbol names. It never serializes pointers, heap contents,
source text, arguments, locals or raw stacks. The list is checked for cycles,
alignment, used/capacity consistency and bounds. No per-allocation breakpoint is
installed, and no compiler source or allocator behavior changes.

Each observed arena is aggregated by caller, including maximum individual
arena size and cumulative release totals. **Cumulative released bytes are not
simultaneously live memory.** Used bytes include allocator alignment padding.
Capacity excludes chunk headers; neither value includes malloc metadata,
non-arena graph allocations, runtime heap, stacks or shared mappings. The
census is at release, not at every allocation or a proof of maximum heap use.
An inline `source_free` would not be counted as an out-of-line call.

Process `/proc` RSS, PSS, private clean/dirty bytes, swap and high-water RSS are
read at `compile_source`, `frontend_link` and `zx_encode_graph` entry/return,
and around releases of arenas at least 1 MiB. These are the stopped compiler's
own measurements, excluding GDB's process memory. RSS/PSS includes other heap
and mappings; it cannot be equated to live requested arena bytes. PSS depends
on which mappings other running processes share. Allocator retention can keep
RSS high after live objects are freed. There is no malloc trim or cache flush.

Limits: 8192 free events, 128 caller groups, 32768 chunks per arena, one million
total walked chunks, 1 GiB capacity per arena, 256 snapshots, 512 KiB report and
60 s per debugger command. The reused bounded command supervisor limits stderr
to 192 KiB and kills the command group on failure. A subreaper also kills and
reaps adopted inferiors. GDB auto-load, index cache and debuginfod are disabled.
Missing/ambiguous or unbalanced phase boundaries reject the capture. Stop-time
CPU and pipeline RSS are explicitly diagnostic, with no elapsed-speed claim.

## Fixture and identities

`memory-fixture.c` includes the actual `core/arena.c` source. Its private optimized
PIE executable proves the actual host layout (head offset 0, 64-byte chunk
header, 16-byte alignment) and exercises an empty arena, small/large requests,
alignment rounding, unused chunk space and a zero-length request. The oracle
expects four chunks, 1,184,160 used bytes, 1,249,664 capacity bytes, 65,504 slack
bytes and 256 header bytes. Direct/debugger output must match exactly. Entry,
large release and return checkpoints must all occur. A missing boundary and
wrong layout must fail before executing the fixture.

`memory-fixture-attempt1.json` and `memory-fixture-attempt2.json` retain two early
fixture failures. GCC had cloned the private static function, leaving the
requested boundary absent. The second attempt preserves the otherwise-correct
three-chunk census and matching output. `noipa` keeps the fixture boundary
intact; explicit breakpoint and balanced-checkpoint validation rejects missing
boundaries. `memory-fixture-initial.json` is the initial successful four-chunk
check before supervisor/identity and negative-case checks were extended.
`memory-fixture.json` is the current checked fixture receipt.

The driver freezes executable, compiler archive/metadata, frontend archives,
allocator translation-unit dependencies, cc/GDB and diagnostic tools. The
allocator dependencies must match the recorded archive build. This validates
the census layout; it does not assert that every other current source matches
the frozen compiler's build inputs. App captures additionally freeze tracked
and relevant untracked app/local-module source and declared asset files,
lock/config files and reference includes. Any drift or image mismatch rejects
the capture. Temporary caches/images and fixture executables are task-owned;
shared caches and outputs are preserved. No normal wrapper auto-rebuild runs.

## Reproduce

Run plain commands via registered `desktop_run`, serially under the managed
resource budget. The output destination must be new. Coordinate a short window
with other compiler/output users before app captures; no project-wide lock is
held during private preparation.

```sh
python3 tests/benchmarks/platform-runners/compiler-speed-analysis/memory-profile.py fixture tests/benchmarks/platform-runners/compiler-speed-analysis/memory-fixture.json
python3 tests/benchmarks/platform-runners/compiler-speed-analysis/memory-profile.py breeze tests/benchmarks/platform-runners/compiler-speed-analysis/memory-breeze.json
python3 tests/benchmarks/platform-runners/compiler-speed-analysis/memory-profile.py practice tests/benchmarks/platform-runners/compiler-speed-analysis/memory-practice.json
```

Each app gets a direct build and a debugger build with separate private caches;
both ZX images must pass inspection and match byte for byte. Installation
restores declared packages into that private namespace; existing reference
includes are shared read-only. Failed captures retain their available structured
evidence and an error category, without serializing source-bearing diagnostics.
The receipt stores command CPU/RSS metadata, not a repeated performance baseline.

## Real-app arena results

Both serial captures were accepted on frozen compiler SHA-256
`08b5bed97cdf1e9fa927ae52e8e8f3a99c66bc576edda285ef0c324e8872849d`.
Each direct/debugger image was inspected and matched exactly. App/local-module
source manifests contained 3651/2130 paths. These are later inputs and images
than the historical counter and caller campaigns.

| Diagnostic | Breeze | Practice |
|---|---:|---:|
| Frontend arena used at release, MiB | 463.868 | 247.515 |
| Frontend arena capacity, MiB | 481.659 | 263.006 |
| Unused arena capacity, MiB | 17.792 | 15.491 |
| Frontend arena chunks | 7239 | 3975 |
| Compiler RSS before / after frontend release, MiB | 573.418 / 573.418 | 310.625 / 310.625 |
| Direct command largest-child high-water RSS, MiB | 572.961 | 309.332 |

Frontend storage is retained until after linking. Most requested capacity is
used, so reducing unused chunk space alone has limited headroom: 3.69%/5.89%
of this arena capacity. Arena headers total only 0.442/0.243 MiB. After the
frontend frees its chunks, stopped-process RSS did not immediately fall in
either capture. That is consistent with allocator retention; it is not evidence
that `source_free` leaves live allocations or a reason to report a leak.

The full arena retains 486400592/259538400 used bytes. This measurement does not
yet identify how much belongs to syntax, types, symbols, source text or temporary
arrays. Next attribute allocation categories and lifetimes, then remove redundant
storage/work. Do not select a cache or primitive-type interning change before
checking mutations and alias semantics.

Held-type scratch maxima were only 3.959/1.565 MiB used, 5.3125/2.125 MiB
capacity. Operand replay scratch was 1.043/0.443 MiB used. Breeze additionally
freed 1977 `builtin_supplies` scratch arenas with at most 2048 used bytes each;
their cumulative capacity was 123.5625 MiB but they were not all live together.
This suggests allocation churn to investigate, not a 124 MiB peak-memory saving.

Process status high-water readings in the raw boundary snapshots are not strictly
monotonic on this host, and differ slightly from command `wait4` high-water values.
Do not merge them or claim the largest sampled boundary is the exact overall
peak. GDB perturbs execution, and neither capture provides a latency comparison.
`memory-review.py` independently checked fixture/negative cases, tool identities,
all free/chunk count conservation, phase balance and matching image receipts
without running the compiler. It does not rerun the deleted temporary images.
