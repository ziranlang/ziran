# C99 adjacent string joining: real compiler memory reduction

Compiler [d5f3073570f93c8ddc2f9148b302e80a7ba7dc79](https://git.waozi.xyz/ziran/ziran-compiler/commit/d5f3073570f93c8ddc2f9148b302e80a7ba7dc79)
replaces repeated adjacent-string prefix copies with one checked allocation and
one copy per fragment. All intermediate prefixes previously lived in the frontend
arena until compilation ended. Single literals retain the existing borrowed text
path. Wide conversion and embedded nulls retain their original behavior.

## Matched real applications

Seven alternating pairs per app, following one retained, unscored warmup pair.
Every process compiles the complete app and its dependencies into ZX. Compiler
profiling and C99 caching are disabled. Private package/syntax caches and OS
pages are warm. Installation, linking the diagnostic executables and image
inspection are outside the build timer. These are fresh-process source→ZX runs,
not a new clean/warm/edit all-language matrix.

| App | Original median / p95 ms | Candidate median / p95 ms | Original / candidate CPU median ms | Original / candidate peak RSS median MiB |
|---|---:|---:|---:|---:|
| Breeze | 1837.458 / 1925.228 | 1771.426 / 2133.180 | 1834.379 / 1763.440 | 572.723 / 532.813 |
| Practice | 817.896 / 983.012 | 769.498 / 881.116 | 812.122 / 759.835 | 309.316 / 271.164 |

Breeze median RSS falls **39.910 MiB (6.97%)**; Practice falls **38.152 MiB
(12.33%)**. Every candidate RSS sample is below every original sample:
Breeze 531.402–533.906 versus 570.336–574.508 MiB; Practice 270.809–272.016
versus 308.746–309.902 MiB. RSS is `wait4` largest individual child high water,
not aggregate cgroup peak, PSS, requested heap or retained arena bytes. Each
timed command directly executes the compiler. There is no debugger or allocation
meter in these timing runs; the Python supervisor is outside the child RSS.

Median elapsed ratios are **1.037× / 1.063×**. Candidate wins only **2/7**
Breeze elapsed pairs and **6/7** Practice pairs. Breeze p95 worsens 10.8%; with
seven observations, nearest-rank p95 is the maximum. Shared-host noise and small
sample size prevent a stable Breeze speed claim. This is a measured memory win,
with modest median speed movement, **not the requested overall 1.5× result**.
Do not divide these later measurements into historical changing-input baselines.

### Isolation and provenance

`strings-pairs.py` streams the original parser unit from Git, at the parent of
the above commit, into the C compiler; it never writes an old source file or
changes the canonical checkout. Current parser compilation reproduces the
canonical frontend archive's `parser.o` byte for byte. Reconstructing that
archive from its five members also reproduces its bytes before replacing only
the parser member. Both variants use the same current remaining objects,
compiler archive, frontend archives, compiler flags and linker settings.

The candidate private link reproduces production **byte for byte**, SHA-256
`a4b797e0fb15a00a66b3cd6494e990f1ec5167829f049fe8cde239e0d9db853c`.
This avoids borrowing an older compiler executable containing unrelated changes.
Temporary objects, archives, executables, images and private caches are deleted
on completion. Shared outputs and caches remain untouched. There is no source
checkout copy, worktree, global clean, alternate allocator or skipped body.

Compiler/archive/tool and app/transitive source/reference identities are checked
before and after each pair. Every original/candidate image is inspected and
matches byte for byte: 16 images per app, including warmups. Their hashes are
also the same as the previous allocation captures, but those older epochs are
not used for the matched timing denominator. The harness retains every row.

## Semantics and allocation diagnostics

Three C99 saved-image fixtures run through both private compilers and the
canonical runner, compared with native GCC or the existing fixture oracle.
All images and outputs match. The new fixture has 4096 fragments, empty joins,
embedded nulls, narrow/wide combinations, BMP/non-BMP Unicode and wide nulls.
Its static array is 20,481 bytes. Initial single diagnostic largest-child RSS
was 65,764→21,284 KiB; the latter can include a Python parent high-water floor.
That single synthetic result is separate from the repeated real-app table.

`strings-memory.py` repeats the bounded native allocation fixture before each
app capture. Private unmetered links reproduce production, and metered/control
app images match. The fixed meter is 640 KiB and the original allocator runs.
The fixture verifies arena reuse and an explicitly untracked 16-byte same-unit
allocation. No metered timing or RSS is used for the headline table.

| Retained frontend arena used | Earlier allocation epoch MiB | Current MiB | Difference MiB |
|---|---:|---:|---:|
| Breeze | 463.868 | 432.665 | −31.203 |
| Practice | 247.515 | 216.359 | −31.156 |

These allocation totals span compiler epochs. App source/reference manifests
and images match; the compiler change is not isolated in that comparison.
It corroborates removal of roughly 31 MiB of prefix storage, but the independent
matched private controls above establish the actual RSS reduction. Retained
arena bytes and peak RSS measure different things and must not be equated.

## Verification and delivery

`strings-review.py` independently checks saved fixture oracles, identities,
allocation conservation/residuals, private candidate identity, every image,
pair ordering and all 32 app rows, then recomputes the medians and p95 values.
No failed or discarded measured app rows occurred in these two campaigns.

Managed `desktop_run` receipts:

- Canonical fixture before/after: `67093dabf7495df1d1cfc9785f7723031141` / `7f4a6646302fda3cf74779408cd9fc0943b8`.
- Normal serial make: `6ad300fd48fbc9794d106b72eefd970b8c08` (already current after another shared rebuild).
- Allocation Breeze/Practice: `074ebf9473f3b8b7e2419b77f7ba2275679b` / `8c273565538759c35b438a9746bbc2ded418`.
- Matched Breeze/Practice: `decd74208b50fb4270ac9889c581c5383f2d` / `169d0979255bcaf55cf468b996e50779d42b`.
- Independent saved-evidence review: `2c7e1e63971c20622a50fafc20cf2598504c`.
- Source/fixture formatting: `22cc85846b8bee8de0c103f6191f8a396142`.
- Four Python tools parse: `bbe9e464bf63845e9028aa8d02ffba48b454`. The repository formatter does not cover Python or Markdown; its attempted invocation checked no files. C source/fixture formatting passed separately.
- Both owner reports' memory tables, target limitation and code fences: `3e8d9281f71c8994208b734a7d4e3848bd32`.

Compiler change committed and pushed; CI not checked yet. No release or install.
The [nine-input language table](language-results.md) remains its explicitly
identified historical clean/warm/edit baseline. Follow-up priority is redundant
frontend syntax/type storage and lifetimes, with mutation/alias correctness
verified before any type interning. Full 1.5× acceptance remains open.
