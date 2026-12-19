# GUI benchmarks — era-correct baselines, 2026-12-18

Lane: zx04 (scalar native calls + GUI harness repair). Machine: Framework,
`taskset -c 31` + `flock /tmp/zx04-perf.aI5Mzl3l/bench.lock`, 2026-12-18
11:53–12:16. This run implements the coordinator directive: build the
baseline apps with the module pins of the baseline commit's own era, not
today's pins. Numbers from the harness report, copied verbatim to
`gui-era-baseline-20261218.json` in this folder; `baseline_pins` in that
snapshot records the full pin set.

## What was measured

Five applications × baseline variant, 4 native sessions each (20
sessions), against the pinned baseline toolchain d78951a81 (host bytes
copied unchanged from the earlier run; sha256 under `hosts`).

**Era methodology.** The baseline toolchain's tree had empty module
directories (gitlink shells), and the live waozi working trees resolve
every package through machine-local links — that is how today's modules
leaked into earlier baseline builds and tripped the descriptor refusals
(`ziran/assets` / `ziran/scroll: imageFormat requires public entries and
must be ZX04`). The rerun materializes a private export: d78951a81's 98
module gitlinks unpacked from their nested repos, era commits of all nine
waozi repos involved (diary 5233ccca, practice c7cbbd2a, breeze b4afe40f,
entity 464c1e2b, grants 035a12a9, habits 4e9c60b9, lumi 9b411e00, apps
fd56cdd4, printing b73685c9), per-export `ziran.local.toml` links trimmed
to exactly each era lock's package set, and install stamps recomputed as
sha256 of `"modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n" +
ziran.lock bytes` (algorithm verified against a live marker). The harness
ran from a private root; the shared build/ was untouched. Smoke test
before the run: era breeze builds and links under the baseline toolchain
(59.7 MB image).

## Cold start to first frame (ms, median of 4 native sessions)

| App | Native baseline (era pins) | Native current | Web (Chromium) |
|---|---|---|---|
| counter | 55.5 | 69.8 (12-17 run) | 67.6 (12-17 run) |
| account-forms | 61.9 | 62.0 (12-17 run) | 67.7 (12-17 run) |
| diary | 172.5 | — | — |
| practice | 402.5 | 887.5 (12-17 run) | — |
| breeze | 557.4 | 1139.5 (12-17 run) | — |

Diary's baseline row is the first ever recorded (the earlier runs could
not build diary at all). Practice and breeze baselines are now era-clean;
the 12-17 current numbers in the table came from the load-perturbed
overnight run (/tmp hit 100% mid-run), so the current-vs-baseline deltas
are not yet a clean comparison — they need current rows measured under
today's conditions, which are blocked (below).

## Failures (verbatim in the JSON)

1. **diary-scroll × 4 sessions (baseline)**: "no pixel change after wheel
   scrolling" in the era diary build. Era typing works and the view
   renders; the wheel step shows no pixels moving in the 5233ccca diary.
   Looks like an era-content artifact (the scrollable entry list evolved
   after the baseline commit), kept verbatim.
2. **Diary/practice/breeze current+web builds (shared tree)**: the waozi
   links refactor is landing piecemeal — diary `journal.tsx:6: module
   does not export LinkProvider`, practice `state.ts:21: module does not
   export LinkEdit`, breeze via `waozi/habits/links/contracts.ts:4:
   unknown type export LinkView`. Practice (01:25) and breeze (03:19)
   were pushed after the last clean run; the working trees do not build
   against each other. Fix belongs to the apps lane: land a consistent
   link set across diary/practice/breeze/habits/entity.

Also corrected from last night's report: the practice/breeze web build
failures there were NOT the arch2 duplicate (that was diary only) — their
web builds died mid-emcc from the /tmp tmpfs fill. This rerun used a
redirected TMPDIR; the web legs rerun cleanly once the apps lane
unblocks them.

## Current commit at run time

Shared tree HEAD recorded by the harness: a662aa736 (local master tip;
origin/master carried f0bb37e86, the landed exported-slot identity
widening, at run time). The widened compiler is not part of either GUI
toolchain measured here.

## Follow-ups

- Diary/practice/breeze current+web legs: rerun when the apps lane lands
  a consistent links set; then current and baseline medians are directly
  comparable.
- The diary-scroll baseline failure may deserve a harness note once
  confirmed as era content (scroll requires entries the era app has not
  seeded).
