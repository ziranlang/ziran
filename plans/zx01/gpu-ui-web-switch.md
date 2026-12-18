# GPU/UI lane — web canvas switch, 2026-12-17

Session: agy-ziran-zx-shared-gpu-ui-4 (task ea330b82…). Single GPU/UI lane; the
web canvas switch, accessibility layer, box-sizing screenshots, scene memory and
Linux GPU follow-ups belong here. Reports land in this file; the summary goes to
Main when slices land.

## Fixed today (verified in probes; suites pending/landed)

- **img error-event sentinel** (`src/zx/ui/tree.c`): node init zeroed
  `error_event` and `dismiss_event` — index 0 looks like a bound handler, so
  every failing image dispatched to VOID events slot 0 → `TypeError: value is
  not callable` on any `<img src>` whose resource failed. Both fields now init
  to 0xffff.
- **web wasm reader imports** (`src/zx/reader.ts`): standalone wasm needs
  `wasi_snapshot_preview1` imports for `clock_time_get` (C core `clock_gettime`)
  and `environ_sizes_get`/`environ_get` (getenv). Without them every web build
  died at reader instantiation; this also repairs the gui-benchmark web leg's
  `bundle_fatal`-masked failure reported by Main.
- **popper placement** (`src/zx/ui/tree.c`): `document.querySelector` ran
  mid-walk against a cleared bundle, so mat_popper got a null anchor on the
  first build and nothing scheduled a retry. `zx_ui_lookup_element` resolves
  against a snapshot of the last completed tree, and a miss during a build now
  registers a bounds read so the settle loop rebuilds once the element exists.
- **portal-to-body semantics** (`src/accessibility.c`,
  `src/platform/web/semantics.ts`): the semantics mirror root is the page's own
  `body`, and the a11y walk treats a `portal="body"` wrapper as transparent —
  its children hang directly off the portal target, as they would off a
  document body. Mirror elements are tagged `data-ziran-node`.
- **error handler refresh** (`src/zx/ui/internal.h`, `src/zx/ui/tree.c`,
  `src/zx/ui/host.c`): an onError handler that sets state ran inside the
  refresh with no input event to wake the host, so the web loop idled forever
  and e.g. Avatar never swapped its broken image for the fallback. Dispatch now
  sets `refresh_pending`, which the frame path consumes as a rebuild and the
  delay path reports as "more work soon".

## In flight

- MUI suite rerun (260), React suite (83), CUI suite (20) after the C-core
  changes; make check; web GPU tests; app builds.
- account-forms click latency: bisect harness prepared in
  /mnt/storage/Projects/tmp/ziran-bisect-1217 (private clone; threshold 45 ms,
  baseline 24.7 ms, current 76.7 ms). Suspects: document stylesheet swap on
  nav clicks forcing full restyle+relayout (ccec0471a), box-sizing layout work
  (3c001c754), a11y document variant (5105dfecb).
- counter CPU/RSS regression from the same report.

## Blockers seen (shared-tree races, all resolved by their lanes)

- packages lane: package_update.c half-done edit broke ziran-compile.
- zx-load-time lane: read03.h zxload profiling churn broke compiler and
  zx-reader builds repeatedly; while their profiling is in, every web build
  needs the reader.ts wasi imports above.
- import-boundary lane (23:1x): premature WIP rule in src/compiler/modules.c
  rejected every relative import from dirs without a project manifest — prime
  probes, all four UI coverage suites (mkdtemp scratch dirs importing
  modules/react+mui) and the site_mui/site_cui gallery entries. Coordinator
  ruled: package lane removes it from the shared tree (keeps a patch for its
  own builds), lands it only after package-name resolution works in-repo and
  a codemod migrates every importer (coverage runners, gallery entries).
  GPU/UI lane: no workarounds; run gates once modules.c is back to HEAD
  behaviour. Prime-dir manifest workaround attempt was cleaned up unrun.
