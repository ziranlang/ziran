# GUI benchmarks — current run, 2026-12-17

Lane: zx01 GUI benchmark harness + site section. Machine: Framework (taskset -c 31,
flock /tmp/zx04-perf.aI5Mzl3l/bench.lock — all heavy benchmark work serialized, no other
measurement concurrent). Numbers from `build/gui/report.json` (copied verbatim to
`gui-current-20261217.json` in this folder); generated site data:
`site/assets/gui-benchmarks.json`, rendered by `site/assets/benchmarks.js` on
ziran-lang.org/benchmarks#gui-benchmarks.

## What was measured

Five applications × three variants, 4 native sessions per variant (8 per app across
current/baseline) and 10 web visits per app:

- `counter` — examples/counter.tsx
- `account-forms` — examples/account-forms/main.tsx
- `diary` — waozi/diary
- `practice` — waozi/practice
- `breeze` — waozi/breeze

Variants: `current` = the checkout at commit 059ce3dd68ea (recorded at run start;
includes other lanes' uncommitted src/ edits as they were during the 19:58–20:05 run);
`baseline` = pinned d78951a817b7edc2060c60016397f9f3c6de4970; `web` = the same current
checkout built for web and driven in headless Chromium (playwright-core,
/usr/bin/chromium, private profile per visit).

Measurements per variant: cold start to first frame (spawn → first presented frame,
verified by pixel-hash stamp), steady frame interval p50/p90/p99 during scripted phases
(scroll, typing, animation), input-to-frame latency for click/typing/scroll, CPU per
frame (process jiffies ÷ frames), peak RSS (max of wait4 ru_maxrss and /proc sampling),
image size + sha256. Host toolchain sha256s are in the JSON (`hosts`).

## Numbers

(median across 4 native sessions or 10 web visits; "—" = variant not measured, see failures)

### Cold start to first frame (ms)

| App | Native current | Native baseline | Web (Chromium) |
|---|---|---|---|
| counter | 48.0 | 48.4 | 67.6 |
| account-forms | 89.8 | 90.0 | 67.7 |
| diary | 118.5 | — | — |
| practice | — | — | — |
| breeze | — | — | — |

### Frame interval p50/p90 (ms) during scripted phases

| App | Variant | Scroll p50/p90 | Typing p50/p90 | Animation p50/p90 |
|---|---|---|---|---|
| account-forms | current | — | 126.6 / 358.0 (n=48) | — |
| account-forms | baseline | — | 247.5 / 411.7 (n=31) | — |
| account-forms | web | — | 16.7 / 18.7 (n=1678) | — |

counter records whole-run frame intervals (n=28 native current, n=28 baseline,
n=1457 web) rather than per-phase; diary reaches first frame then crashes (below);
practice/breeze did not build this run.

### Input-to-frame latency (ms, median)

| App | Click cur/base/web | Typing cur/base/web | Scroll cur/base/web |
|---|---|---|---|
| counter | 3.70 / 2.13 / 4.60 | — / — / — | — / — / — |
| account-forms | 76.68 / 24.70 / 18.60 | 0.72 / 0.93 / 7.40 | — / — / — |
| diary | — / — / — | — / — / — | — / — / — |
| practice | — | — | — |
| breeze | — | — | — |

### CPU per frame, peak RSS, image size

| App | CPU/frame cur/base/web (ms) | RSS cur/base/web (MiB) | Image cur/base/web (MiB) |
|---|---|---|---|
| counter | 0.938 / 0.312 / 2.612 | 128.6 / 30.0 / 363.8 | 0.00 / 0.01 / 2.48 |
| account-forms | 5.385 / 0.571 / 6.154 | 152.3 / 44.0 / 390.6 | 0.25 / 0.20 / 2.72 |
| diary | — / — / — | 175.1 / — / 0.0 | 11.36 / — / 18.73 |
| practice | — / — / — | — / — / — | — / — / — |
| breeze | — / — / — | — / — / — | — / — / — |

diary web RSS 0.0 with image 18.73 MiB means the image built but every visit died
before any CPU/RSS sampling (see failures).

## Failures and why (every one; full head+tail reasons verbatim in the JSON)

- `diary` build baseline — the pinned baseline toolchain refuses the checkout's
  module images: `ziran: ziran/argon2id: imageFormat requires public entries and must
  be ZX04` (diary's ziran.toml links module sources by relative path into the main
  checkout, which now emits ZX01; unavoidable without rewriting the app repos).
- `practice` build baseline / `breeze` build baseline — same ZX04 refusal
  (`ziran/assets`, `ziran/scroll` respectively).
- `practice` build current + build web — the practice repo itself is broken right
  now (a lane mid-refactor): `/mnt/storage/Projects/waozi/practice/content/preview.ts:4:1:
  module or resource does not exist: ./preview/salutation-en-default.bin`.
- `breeze` build current + build web — cascade of the same broken practice repo
  (breeze links waozi/practice as a package). Note: the earlier
  `wasm-ld: error: duplicate symbol: bundle_fatal` web regression (seen in the 19:38
  campaign) is masked by this earlier failure; it still exists behind it.
- `diary` build web succeeded, but 10/10 visits died: the typed-core
  "unbox type mismatch" regression (src/zx/typed.h:311, introduced 33df30b0d) crashes
  the app at startup in the web host.
- `diary` sessions 1–4 — each native session reached first frame (cold start above)
  then crashed from the same unbox regression; the harness then logs
  `<Xlib.error.BadDrawable>` when stamping pixels of the dead window (3 reads per
  session, 12 entries).
- Earlier this session two transient build failures from lanes editing shared src/
  mid-campaign were captured verbatim (`src/ui/bounds.c fprintf`, then
  `src/zx/ui/tree.c lookup_names undeclared`) — both resolved by their lanes and
  counter current measures cleanly in this run.

## Reading

- counter and account-forms are stable and fast: cold start 48–90 ms native (current
  ≈ baseline within noise), 67.7 ms in Chromium including browser navigation.
- account-forms typing phase: current p50 126.6 ms vs baseline 247.5 ms — current
  renders the typed frame ~2× quicker at p50; p90 similar direction (358 vs 412).
- account-forms click input-to-frame regressed: 76.7 ms current vs 24.7 ms baseline
  (web 18.6 ms) — worth a look by the ui lane; counter's click latency is fine.
- Native peak RSS is much lower than the web host process tree (30–175 MiB vs
  364–391 MiB) — expected; the web RSS is the whole Chromium process group.
- The typed-core unbox regression and the practice repo's missing resource are the
  blockers for diary/practice/breeze numbers; the site timeline takes more runs as
  those lanes land, and the same harness reproduces this whole table with one command.

## Disclosures

- Concurrent load: other lanes were building/editing the same checkout during the
  run; heavy benchmark work was serialized under flock + CPU pin 31, but the measured
  processes share the machine. The `current` variant includes other lanes' uncommitted
  src/ changes as of the run window (19:58–20:05).
- Baseline builds of diary/practice/breeze cannot be produced from this checkout
  without rewriting the apps' ziran.toml package links (ZX04 vs ZX01 above); the
  baseline column is empty rather than faked.
- Web builds of practice/breeze carry an unresolved web-target regression behind the
  practice-resource failure: `wasm-ld: error: duplicate symbol: bundle_fatal`
  (web_1.o vs host.o), first captured in the 19:38 campaign.
- Harness: tests/benchmarks/gui/run.py (committed this run) — one command reproduces
  everything: `python3 -B tests/benchmarks/gui/run.py --sessions 8 --variants
  current,baseline,web --output build/gui/report.json`.
