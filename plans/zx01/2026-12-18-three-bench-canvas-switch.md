# Three.js benchmark on the web canvas switch — lane report, 2026-12-18

Owns the first official `tests/benchmarks/three` execution failure
(e1bda2dda4a944b26f3d8c0d3b12de2510e4: TS7006 `app-animated.tsx:25` plus four
more tsc errors).

## Causes and fixes (commit e1112cd4f, pushed)

1. **Strict typecheck.** `modules/react/index.d.ts` is generated with
   `export const useState: any`, so the functional updaters
   `(f) => …`, `(c) => …` were implicit-any parameters under `strict`
   (five TS7006 across `app-animated.tsx` and `app-lit-scene.tsx`; only the
   Ziran-side pass, `tsconfig.ziran.json`). The MUI apps pass only because
   they never use functional updaters. Fix: name the updater parameter types
   in the two apps — accepted identically by `@types/react`
   (`(prev: number) => number`) and by the SDK's dynamic `any`; the shared
   sources stay ordinary React.
2. **Web canvas switch.** The committed switch (7529972dc and friends)
   removed the DOM view renderer: the web runtime now mounts one
   full-viewport scene canvas (`position:fixed; inset:0`) and `build_inner`
   requires a `window` root (`tree.c:1030`). The Dec-16 recorded suite ran
   against the DOM host, so the harness predates the switch. Fix:
   - `harness/ziran-main.tsx` wraps the app in `<window>` like the examples
     (`#root` stays as the inner `<main>`, so state reads are unchanged).
   - `run.ts` sizes the page to the manifest canvas box on both runtimes —
     the ZX scene canvas box then equals the React three.js canvas and the
     manifest — and drops the React page body margin so the canvas sits at
     the viewport origin.
   - The probe arms each step interval on `pointerup`: the scene canvas
     `preventDefault()`s `pointerdown`, which suppresses the derived
     `click`, so the old window-level click listener never fired (the app
     itself received the tap through the C pointer path).
   - README timing wording updated to match.

## Verified

- `tsc -p tsconfig.ziran.json --noEmit` and the npm-package pass both green.
- `--parity-only` focused run green on both apps: state OK, canvas OK,
  pixels 99.78% (animated) and 99.72% (lit-scene) within tolerance 8 —
  same band as the Dec-16 DOM-host recording (99.7760%).
- Prettier clean on changed paths.

## Heavy run — complete

Full official timing (4 pairs × 2 warmup + 5 samples × 2 runtimes × 2 apps,
20 samples per runtime per workload) under
`flock /tmp/zx04-perf.aI5Mzl3l/bench.lock` with private Xvfb env and
`TMPDIR=/mnt/storage/Projects/tmp/ziran-all-bench.k79NIJpR`; report at
`/mnt/storage/Projects/tmp/ziran-all-bench.k79NIJpR/three-fixed.json`,
measured 2026-12-19T03:36Z, ziran base `10fa036185` (tree carries sibling
WIP), module three `53a2dbe2`. Parity in the report itself: both apps pass
(animated 99.78%, lit-scene 99.72% within tolerance 8, canvas 640×360 on
both runtimes).

Medians (p95), React vs Ziran:

| workload | React | Ziran | reactToZx |
|---|---|---|---|
| Load animated | 336.45 (351.20) | 388.40 (487.40) | 0.87 |
| Click the box | 1.10 (1.40) | 5.00 (6.30) | 0.22 |
| Animate animated | 16.66 (16.92) | 2.33 (2.91) | 7.15 |
| Load lit-scene | 358.25 (427.50) | 492.15 (565.90) | 0.73 |
| Click the sphere | 2.00 (2.70) | 3.90 (5.00) | 0.51 |
| Click the cylinder | 1.10 (1.30) | 3.25 (4.60) | 0.34 |
| Animate lit-scene | 16.65 (16.90) | 2.17 (2.60) | 7.69 |

Against the Dec-16 DOM-host recording (`plans/zx01/suites/three.json`):
DOM frame-counter intervals improved to 2.17–2.33 ms from 3.64–4.07 ms
(reactToZx 7.15/7.69 from 4.10/4.58); lit-scene startup halved (492 ms from
822 ms); animated startup and the click steps read 0.3–2 ms slower than the
DOM host but stay in the same magnitude. These frame numbers are the page's
observed frame-counter cadence, not compositor-presented FPS on either
runtime. Not a strict apples-to-apples comparison: the viewport is now the
640×360 canvas box instead of 800×640 and step intervals arm on `pointerup`
on both runtimes.

## For the coordinator

- `tests/benchmarks/mui/harness/ziran-main.tsx` still exports a bare
  `<main id="root">`; under the canvas switch its web side will hit the same
  `root UI element must be window` error. Same one-line window wrap plus the
  viewport treatment applies, but MUI apps measure click/keydown workloads
  on elements below the canvas, so it needs its own pass — not done in this
  lane.
- The first official three execution also surfaced a one-off
  `main.js:19:276 ERROR: Expected ")" but found ";"` from esbuild during the
  ZX web build; it did not reproduce across four later builds and is
  consistent with a concurrent shared-compiler rebuild mid-run (known WIP
  bake). Worth knowing if an official run trips on it again.
