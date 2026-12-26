# Retained frontend allocation callers

`allocation-profile.py` privately links the existing compiler archive and
frontend archives; it never rebuilds or replaces shared outputs. Its unmetered
private link must match the production executable byte for byte. A second link
adds fixed 640 KiB diagnostic tables and GNU `--wrap` for external `source_alloc`
and `source_free` references. Every allocation still calls the original allocator.
There is no cache, alternative allocator, operation skipping or implementation
change. These are unscored attribution captures, not timing or RSS comparisons.

The meter tracks caller return offsets and rounded requested bytes per arena.
At release it counts actual chunk used/capacity fields and retains callers for
the largest released arena. Return offsets are relative to the private PIE image;
`nm` ranges resolve the instruction before each return address. No absolute
addresses, arena pointers, heap contents or raw stack data are serialized.
Symbol labels include inlined work and do not identify every source allocation
expression. The private executable hash and resolved offsets are retained;
temporary executables are removed after validation.

References within the allocator translation unit, notably `source_text` calling
`source_alloc`, bypass GNU wrapping. Coverage is therefore measured explicitly:
actual used arena bytes minus attributed rounded requests is a residual, not
zero. The fixture proves this with exactly 16 untracked bytes, plus alignment,
empty/large/zero-sized requests, arena release/reuse, nine wrapped calls, four
frees, five chunks, 1,184,176 used bytes and matching original/metered output.
The earlier `allocation-fixture-initial.json` passed before reuse was added.

Tables have 8192 slots; overflow rejects the diagnostic. Arena walks are bounded
to 32768 chunks and 1 GiB used bytes; at most 8192 frees are accepted. Commands
use the existing bounded supervisor, task-owned temporary outputs/private caches,
and fixed executable/archive/frontend/tool and app/local-module manifests.
Both app images must pass inspection and match exactly. These manifests do not
prove that every current compiler source is the executable's build preimage.

## Accepted app results

Frozen production executable:
`0ad8ced2e71e68c43b4227a3205265ad7b7cc780b8c97c452ec31b7f34e4ca5c`.
Both normal private links matched it exactly. Direct/metered images matched
within each app and also matched the prior arena-census images. Retained arena
used bytes differ by only 32 bytes from that earlier, different binary campaign;
the measurements are separate and are not added together.

| Attribution | Breeze | Practice |
|---|---:|---:|
| Largest arena used, MiB | 463.868 | 247.515 |
| Rounded bytes attributed | 93.645% | 95.001% |
| Residual, MiB | 29.480 | 12.372 |
| Wrapped allocation calls in largest arena | 3,042,051 | 1,611,699 |
| `unary_expression` inclusive allocations, MiB | 94.308 | 68.824 |
| `source_node`, MiB | 89.140 | 40.827 |
| `frontend_primitive`, MiB | 51.464 | 17.095 |
| `c99_preprocess`, MiB | 34.406 | 20.694 |
| `frontend_literal`, MiB | 20.741 | 8.498 |
| One large-buffer caller within `unary_expression`, MiB | 31.279 | 31.225 |

Object sizes are Node 184, Type 248, Symbol 152 bytes before the allocator's
16-byte alignment. Do not interpret the `unary_expression` symbol total as only
expression nodes: inlined helpers also allocate buffers and other objects.

Code inspection identified repeated concatenation of adjacent C99 string
literals: each new fragment allocates/copies the entire accumulated prefix and
leaves intermediate buffers in the frontend arena. The large-buffer caller
records 1322/1218 requests, averaging about 24 KiB. This is a concrete candidate
for a single checked total-length allocation and one copy per fragment. It
requires mixed narrow/wide, embedded-null, empty, macro and long-chain tests,
then exact app images and fresh unprofiled memory/CPU/time controls. **No memory
or speed improvement is claimed by this attribution milestone.**

Run the fixture and apps serially via registered `desktop_run` after coordinating
a short compiler identity window; use new output destinations:

```sh
python3 tests/benchmarks/platform-runners/compiler-speed-analysis/allocation-profile.py fixture tests/benchmarks/platform-runners/compiler-speed-analysis/allocation-fixture.json
python3 tests/benchmarks/platform-runners/compiler-speed-analysis/allocation-profile.py breeze tests/benchmarks/platform-runners/compiler-speed-analysis/allocation-breeze.json
python3 tests/benchmarks/platform-runners/compiler-speed-analysis/allocation-profile.py practice tests/benchmarks/platform-runners/compiler-speed-analysis/allocation-practice.json
```
