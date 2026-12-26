# Builtin membership prototype: rejected after real TSX measurement

No production compiler change ships from this experiment. The candidate replaces
`builtin_supplies` signature construction with a membership query sharing the
Array, String, Number and Object member tables. Earlier Breeze attribution found
1,977 temporary arenas in this path, each with a 64 KiB minimum allocation.
Their cumulative capacity is allocation churn, not a simultaneous memory saving.

The exact rejected change and differential fixture are in
`members-candidate.patch`. Reverse application restored only this task's four
compiler edits and removed its fixture. Other sessions' edits remain intact.
Compiler preimage: `180004a595e086d6a1f125643bfb30b231af1b59`.

## Accepted Practice comparison

Seven alternating original/candidate pairs follow a retained, unscored warmup
pair. Each fresh compiler process compiles the full TSX app and dependencies to
ZX, with C99 caching and compiler profiling disabled. Private package/syntax
caches and OS pages are warm. This is not a fresh all-caches-cold measurement
or a new all-language clean/warm/edit table.

| Practice | Original | Candidate |
|---|---:|---:|
| Median elapsed, ms | 985.747 | 1019.628 |
| Nearest-rank p95 elapsed, ms | 1059.875 | 1254.619 |
| Median compiler CPU, ms | 983.847 | 1015.138 |
| Median compiler-child peak RSS, MiB | 270.684 | 270.559 |

Elapsed median worsens **3.44%**, CPU median worsens **3.18%**, and p95 worsens
**18.37%**. The 0.125 MiB RSS difference does not establish a useful memory
improvement. Shared-host variance prevents attributing a stable regression to
this small change, but the experiment provides no whole-app speed win. Reject
the candidate rather than shipping an unproven optimization. Overall 1.5×
acceptance remains open; do not multiply historical speedup ratios.

## Excluded Breeze captures

The first attempt retained ten rows before a stability guard failed. Observed
dependency changes included Routines' `ziran.toml` and lock, and Time's C source
and package metadata. A repeat retained four rows before another guard failure;
Time's README, C source and declarations changed. Both captures are excluded,
including their completed pairs. The chained Practice repeat never started.
`members-drift.json` records the changed identities observed during follow-up;
these snapshots may include changes after the exact rejection instant.

All thirty retained images match within their respective capture, and inspection
succeeded for each. This does not override the source-stability exclusions.
Each capture also passed **2,665** direct membership comparisons against actual
signature construction across arrays, strings, numbers, booleans and symbols,
using table identifiers and absent names. No full compiler suite, runtime
conformance campaign, release or installation was run.

## Isolation and review

`members-pairs.py` uses the existing bounded supervisor and manifests from the
string-joining campaign. Private current lowering compilation reproduces its
production archive member. Original lowering streams directly from Git into the
compiler; only that member is replaced in a temporary archive. The candidate
private link reproduces production byte for byte. All other compiler code,
including the candidate's table-lookup refactoring, is shared by both variants.
This isolates removal of signature construction, not the tiny table refactoring
overhead relative to completely untouched production. Temporary archives,
executables, private caches and outputs are removed automatically. No checkout
is copied; shared caches and outputs remain untouched by the private controls.

The saved driver requires the candidate patch applied to reproduce this
historical experiment; it is not a current-production benchmark command.
`members-review.py` checks saved executable identities, all rows and image
hashes, alternating order, exclusions and fixture receipts, then recomputes
the Practice statistics without compiling.

Managed command receipts:

- Formatting and serial compiler build: `2ff1faabee38c2d93786493072e716ae2c6b`.
- Fixture formatting and Practice pairs: `5bc007db675e2f3ccbb722b0bf3e0792ae0e`.
- First excluded Breeze capture: `2bc1eb13b876e76cad34559e033cd5a97076`.
- Excluded Breeze repeat; Practice repeat did not start: `9c4a68adfcf6bb102017e31678b551a92910`.
- Independent saved-evidence review: `f23abc9150825a4d81cc15e01d664431c547`.

Next investigate the persistent allocations and repeated checking that dominate
real TSX work: primitive types, literals and syntax storage. Primitive types are
mutable, so broad interning requires an alias/mutation audit first. Coordinate
app dependency edits as well as compiler rebuilds for the next timing window.
