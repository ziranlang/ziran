# Held-type diagnostic preparation

Review only. No app measurements or production changes. From the Ziran root run
`python3 tests/benchmarks/platform-runners/compiler-speed-analysis/held-diagnostic-test.py`.
The sibling `held-diagnostic.py` writes the unified diff to stdout. The test checks
its applicability without applying it. It needs the existing native compiler archive,
its dependency manifest and five frontend libraries. It never runs Make or the CLI.

## Identity and oracle

Compiler `377b402b9e12bb31fa495854b25f726f88640ee1` at preparation.

| SHA-256 input or product | Digest |
| --- | --- |
| `semantics/checking/held_types.h` | `607ae2fe30bd9327eb9a83e9c4d5a5f36c52a1778bf8d282bf5fbf34d6e2a111` |
| Generated patch | `6915f4b4593fe59bb0b26997f0def54c9ec1c00ef91174632a5b999c2c3742d9` |
| Metered header in memory | `ef8c4caaedd808e31f92e84fff9ebd9f6e0f1d80c562828bab68e9d7920bfb97` |
| Observed `build/ziran-compile` | `99d25b7880dfd085c9e83b74ba53f9b8ca802a90b9656b1df0e099049f62d08e` |

[Fixture evidence](held-diagnostic-results.json) records the executable only as an observation
of the shared build. Neither fixture invokes it. The earlier GDB run used a different
executable (`255edc5d…`). Its identity was incorrectly carried into the initial
readiness report. The reviewed fixture receipt and the identity recheck both
observed `99d25b78…`.

Run `python3 tests/benchmarks/platform-runners/compiler-speed-analysis/held-diagnostic-test.py --check-preimage`
before any authorized diagnostic window. This checks the executable, archives,
manifest, project dependencies, diagnostic scripts, meter header, fixture and
patch hashes against the receipt without compiling. A mismatch requires a new
identity review before capture.

The oracle links the original uninstrumented solver from the archive after checking
its digest and all project dependencies of `check.c` and `check_flow.c`.
Both fixture builds emit dependency lists. Every project header must be covered
by the verified manifest entries, which are checked again after the run. Only the private probe redirects
`frontend_held_types` to the generated solver via GNU ld wrapping. Both run in
fresh processes. The test rechecks the inputs after both arms.

The small shared-node tree produced identical final type-kind and flag snapshots
and exercised every event category. A second tree sent two loose returns to one
function, recording two result events for one 24-byte allocation. The earlier call
widened to cover number, string and boolean in both arms. These selected states
and counts cannot establish full semantic or traversal-order equivalence.
All three TypeScript images loaded and matched
byte for byte. The plain fixture took zero rounds. The 300 forward callers from
`tests/compiler/held_results.py` needed three rounds across multiple blocks, with
900 result events. The reverse chain reached round 12 with changes still requested.
These checks cover encoding and loading, without executing the images.

## Reading a round

`fields` gives the column order of each sparse row. `kind` is the compiler's numeric
node kind. `visits` includes first-pass structural dispatch. `actions` counts the
operations recorded for replay, including repeated visits to shared nodes. Each
subsequent round must match the first round's action counts by kind.

`eligible` counts visits entering a guarded transfer at least once. It includes
open calls, matched call results, binaries with a loose operand, guarded for-of
processing and entry to hold, target, pattern, result or parameter handling, even
before checking a declared result or individual parameters. This is conservative.
For rounds after the first, sum `actions - eligible` and divide by summed `actions`
to estimate the share outside those transfers. Zero eligibility gives no proof of
safe omission. Future inputs may change and testing guards itself costs CPU.

`mutated` counts visits with at least one observed event. `type`, `symbol` and
`signature` count pointer changes on a node, held symbol or callback signature.
`result` counts inserted results and changed result pointers. Pointer changes do
not establish semantic differences. `loose`, `nullable` and `member` count flag
transitions, including the first global member widening. `parameter` counts slots
changed to any. Events are attributed to the triggering operation and can overlap.
`requests` counts executions of the original changed assignments, even when the
flag was already set. `changed` is the final flag for that round.

## Bounds and decision

Process CPU includes instrumentation inside the round. It excludes initial doubt
settlement, counter clearing, printing and final cleanup. Use replay CPU only as
an optimistic diagnostic ceiling for eliminating all replay. A count fraction
cannot establish a time saving. These timings are unscored.

The meter adds 5,032 bytes of fixed state here, with 48 rows reused for at most
12 rounds. Even at full 64-bit decimal width the log fits within 170 KiB per solve.
No per-node snapshots, arguments or stack contents are logged. Cumulative solver
scratch requests are 16,400 bytes per 1,024-entry block plus 24 per result here,
excluding allocator overhead, spare capacity and frontend allocations. The forward
fixture requested 152,800 bytes. Preparation took 1.351 s with a largest child RSS
of 37,364 KiB. This does not predict application memory.

App capture remains on hold for review and memory coordination. Revalidate binary
and source identities before any released capture. Limit each app to one direct
control and one serial metered capture, retain failures and compare output bytes.
Archive the candidate if replay CPU or conservative dormant share is small.
