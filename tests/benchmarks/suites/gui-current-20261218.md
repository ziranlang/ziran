# GUI benchmarks — current run, 2026-12-18

Lane: zx04 (scalar native calls + GUI harness repair). Machine: Framework,
`taskset -c 31` + `flock /tmp/zx04-perf.aI5Mzl3l/bench.lock` (all heavy
benchmark work serialized), 2026-12-18 00:36–00:49. Toolchain recorded at
run start: commit cb9597449 + the in-flight tree at build time; baseline
pinned d78951a81. Numbers from `build/gui/report.json`, copied verbatim to
`gui-current-20261218.json` in this folder; generated site data:
`site/assets/gui-benchmarks.json`, rendered by `site/assets/benchmarks.js`
on ziran-lang.org/benchmarks#gui-benchmarks.

## What was measured

Five applications × current/baseline/web variants, 8 native sessions per
app split alternating across the two native variants (4+4), 10 headless
Chromium visits for web. The harness is the repaired one (885c81a3b:
top-level InputOutput window attach, map-state gating, resize/destroy
recovery, map-stamp backfill).

**Practice and Breeze recorded their first full harness rows**: 4 sessions
each, zero pixel failures, zero BadMatch, map stamped under both
orderings. Machine context: /tmp (tmpfs) hit 100% mid-run from accumulated
multi-lane scratch (freed ~650M of stale lane scratch mid-run; counts
below are post-cleanup), so treat tonight's absolutes as load-perturbed.

## Cold start to first frame (ms, median of 4 native sessions)

| App | Native current | Native baseline | Web (Chromium) |
|---|---|---|---|
| counter | 69.8 | 60.4 | 67.6 |
| account-forms | 62.0 | 65.8 | 67.7 |
| diary | — | — | — |
| practice | 887.5 | — | — |
| breeze | 1139.5 | — | — |

## Failures (verbatim in the JSON, `failures` array)

1. **Diary (all three variants) and practice/breeze web builds**:
   `waozi/diary/ziran.local.toml` carries machine-local link overrides
   pointing `ziran/icons`, `ziran/ui`, `ziran/text`, `ziran/mesh` at a
   foreign `work/zx-load/arch2/ziran/modules/` experiment tree (idle since
   2026-12-17 22:10). The mixed link set duplicates `ui_scroll_frame`
   (arch2 `modules/ui/motion.c` vs live `modules/ui/motion.c`) and fails
   the link. Fix belongs to the lane that owns the arch2 experiment:
   either refresh the overrides to a consistent tree or restore the live
   module paths.
2. **Practice/breeze baseline builds**: the pinned baseline toolchain
   d78951a81 refuses fresh module descriptors — `ziran: ziran/assets:
   imageFormat requires public entries and must be ZX04` (practice) and
   the same for `ziran/scroll` (breeze). The deps evolved past what the
   baseline pin accepts; the baseline pin needs an owner decision (move
   the pin forward, or hold module descriptors back for the baseline
   window).

## Context

- Practice cold start 763–1030 ms, breeze 892–1281 ms under tonight's
  load; the session-verify driver measured 245–419 ms (practice) on an
  idle machine yesterday with prebuilt packages — protocol and image
  differ, so the runs are not directly comparable.
- counter/account-forms kept full three-variant rows.
- Current commit recorded at run start; packages.c changes that landed
  mid-run (1b9ef9cb1, 46a86b1b6, d2f062c09) are after this toolchain
  snapshot.

## Follow-ups

- Diary/practice-baseline/breeze-baseline/web rows: rerun after the two
  link/format breakages above are resolved by their owners.
- The `cannot read images/<app>.zx` historical rows stay explained by the
  committed harness gating sessions on successful builds (885c81a3b).
