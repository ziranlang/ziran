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

## Fixed tonight (chain3/chain4, 2026-12-18 ~02:00–02:30)

- **Gates through chain3**: compiler probe OK, MUI 260/260 (avatar fix
  suite-confirmed), React 83/83, make check 0/0 — with CUI 17/20.
- **canvas wiped from body** (`src/platform/web/semantics.ts`): the mirror
  root and the runtime canvas both live on `document.body`, and place()'s
  removal loop reclaimed every unlisted child — including `#ziran-ui`. The
  detached canvas made painted() read `.width` of null (theme-repaints-
  surface, named-plot) and left the resize path reading a 0×0 box so the
  viewport never tracked setViewportSize (rgba-resize timeout). MUI/React
  never touch the canvas, which is why they stayed green. Fix: the removal
  loop only reclaims nodes the mirror owns — Text nodes and elements tagged
  `data-ziran-node`; foreign elements survive. The mirror moved onto body
  with the portal work yesterday evening, after CUI's last green run.
- **canvas stacked over the mirror** (follow-up, same file): keeping the
  canvas let reconcile's insertBefore anchor park it as body's LAST child —
  position:fixed, no z-index — so it covered the opacity:0 mirror hit layer
  and swallowed locator clicks (MUI 214/260 on the first post-fix run, all
  interaction cases). Fix: `z-index:1` on `[data-ziran-node]` in the mirror
  stylesheet restores the pre-portal layering (transparent hit layer above
  the paint canvas; z-index:-1 on the canvas would hide under the shell's
  body background). chain6 re-runs MUI + React for cover; CUI 20/20 and
  make check already passed with the place() half of the fix.

## Landed (2026-12-18 ~03:30, pushed d36055fea..5cf60bd9d)

Gates on the committed tree: MUI 260/260, React 83/83, CUI 20/20, make
check clean. Commits, all Waozi only:
- 7529972dc — Wire the C UI core for the web canvas switch (slice 1: C
  core, web C layer, semantics/inspect sources, natives viewSources).
- 08c128798 — Draw input-method composition underlines in the web editor.
- 374c72bef — Switch the web host runtime to the C renderer (slice 2: web
  TS host, deletions of the TS scene layers, coverage suites, browser
  tests, tools; includes the place() foreign-node fix, the mirror z-index
  layering and the 120 s web compile timeout).
- 35ec90123 — Run the site gallery on the shared web runtime (slice 3).
- 5cf60bd9d — Report the GPU/UI lane's web-switch landing.

The gallery runtime dirs are gitignored deploy outputs; the rebuilt
mui/cui/raylib-ts/raygui-ts runtimes are verified in headless Chromium,
not committed.

## Gallery verification (2026-12-18 ~04:00)

**All four runtimes PASS in headless Chromium: mui, cui, raylib-ts,
raygui-ts — zero console errors, painted pixels on every canvas.** The
runtimes are rebuilt from the current tree (gitignored deploy outputs,
not committed); the fixes below landed as ba68777a2. Post-fix gates
(chain8, ~04:15): MUI 260/260, React 83/83, CUI 20/20 behavior cases,
make check clean. First drive found three web-switch gaps:
- **document host missing in sync builds** (`src/platform/web/native.c`):
  the doc builtins were installed inside the async guard, so the CUI
  gallery's sync runtime answered document.querySelector from value.c's
  "requires a DOM host". install_document now covers the ZX_NO_ASYNC
  branch, and querySelector("html"/":root"/"body") resolves through a new
  Module.zxRootId bridge to the host document's real ids — that id is how
  the gallery picks the view and palette.
- **gallery sizing raced the mirror** (`site/assets/gallery.js`): the
  preview-ready handler sized off the first main/[data-ziran-node]
  immediately, before the mirror's first update — raylib/raygui got a
  null view and a ResizeObserver pageerror. The lookup now waits briefly
  and falls back to the runtime canvas.
- Drive-harness fix (private script): gallery iframes stay hidden until
  sized, so the wait uses state "attached".

## In flight

- avatar-unavailable-image-initial trap: FIXED. ASAN (private
  work/web-switch/build-asan host, built via prime/asan-build.sh) traced the
  wasm "memory access out of bounds" to dispose_node free()ing image_url —
  a css-storage pool interior pointer from zx_css_text, not a malloc block
  (free only detected the corruption at the next bind_events realloc).
  Fix: dispose_node no longer frees image_url; the pool owns the string
  (tree.c). Verified: native ASAN run clean 120 s; web probe renders
  0/T with zero console errors; MUI suite 260/260 (chain3, 02:0x).
- Suite gates after the C-core changes: DONE (chain8, above). Web GPU
  tests and app builds still to re-confirm.
- account-forms click latency: SOLVED, landed as a294be8d5 "Keep every
  module initializer in ZX01 images" (pushed, CI not checked yet). The
  bisect (private clone /mnt/storage/Projects/tmp/ziran-bisect-1217;
  step.sh pins the current harness + current app sources onto every rev,
  varies only compiler+host) isolated 1aa87c1ca "Drop unreachable
  functions and modules from ZX01 images" — not the suspected
  stylesheet/box-sizing/a11y commits. prune_program dropped any module
  whose slots nobody reads, but zx_initialize runs every initializer:
  modules/mui/index.ts is a side-effect-only CSS import barrel, so
  packaged account-forms ran unstyled — no transitions or motions keep
  the host render thread warm, and the driver's ~49 ms frame-poll grid
  quantized clicks to ~104 ms. Fix: all module initializers are roots;
  function-level DCE unchanged. account-forms then encodes byte-identical
  to the pre-prune compiler (df811334b088ca95) and interleaved A/B clicks
  (same host, load 26–29) match the good revision: click[1] 51.7/52.0/
  53.5 ms vs good 51.8/52.1/52.5 ms (bad was 103–120 ms).
- counter CPU/RSS "regression": re-scoped — not a regression. The counter
  image is byte-identical from the bad and fixed compilers (counter.tsx
  imports only `signal`; nothing is droppable), so 1aa87c1ca cannot move
  counter CPU or RSS; the reported 0.94 vs 0.31 ms and 129 vs 30 MiB were
  endpoint measurements taken under swinging box load.
- Suite gates re-run post-fix from work/web-switch (BUILD_DIR-private
  compiler): make check green (bindings 127/127). mui 258/260, react
  38/83, cui golden-hash assert — attributed to the rev-2 image landing's
  harness fallout, not this fix: every failure reproduces identically
  with the fixed and the shared compiler (A/B on a minimal no-import
  probe hits the same TS2339), and the zx01-republish lane's
  6fc4cacfb/a009ff75d harness commits landed mid-run while their
  inspect.c WIP sits in the shared tree.

## Input-wake assignment (2026-12-18 ~11:00, landed 2856ff6a9 + 411287267)

Assignment main-gpu-input-wake-1218-1: input must wake the render path
immediately, no poll grid, ≤15 ms click-to-frame on account-forms and
counter with the GUI harness, load stated, before/after.

- **X11 input already presents synchronously** — no poll grid to remove on
  the input path. Evidence: instrumented hosts (HEAD vs this lane's fix,
  stderr timelines in build/gui/work/pair/logs/inst-*.log) show zero
  frame-block frames around clicks; the path is press → `zx_ui_press` →
  `zx_ui_update()` → `platform_apply` + `platform_redraw` inside the
  handler (src/zx/ui/view.c). The frame loop only drives motions.
- **The measured 44 ms was the harness's own grid**: the whole-window grab
  needs ~49 ms at 1000×782, so every stamp quantized onto it. Fixed in
  2856ff6a9: after a click the harness polls a 140×140 box at the click
  point every ~3 ms and stamps the first pixel change; Xvfb delivers no
  DamageNotify (count 0 on every probe) so damage stays diagnostic.
- **411287267 unlocks the motion tail**: input response is unchanged (it
  was already synchronous); discrete input and service events now zero
  `next_frame`, so a transition's first step resumes on the next loop pass
  instead of waiting out the 16 ms tick. Pointer motion keeps the tick as
  its pacing.
- **Numbers** (fixed harness, 4 interleaved reps per cell, identical
  packaged images — forms 056ad748…, counter 5d0cca45… — app pinned to
  CPU 31 per harness, host HEAD a2d526fe vs fix 624db5d1 build):
  counter click medians 4.66/4.61 ms (before/after; steady-state 3.5–5 ms),
  forms 17.13/19.36 ms (13.7–24.5 ms range). Before ≈ after is the
  expected outcome given the synchronous-present mechanism; both cells
  carry the same llvmpipe render cost. Counter's first click of each
  session is 28–37 ms in both cells (cold input path, pre-existing).
- **Load statement**: 1-min load 22–34 all morning (other lanes
  compiling); no idle window yet. An idle re-run is queued behind a load
  watcher (threshold 10) and its numbers will land in this file.
- **Gates**: opcodes, source types, examples tsc and web tsc green with
  both changes. make check's bindings:check fails at shared HEAD for a
  foreign reason: the app submodule carries another lane's in-flight
  links-core.c WIP, and its committed links.d.ts predates the current
  generator's output (typed endpoint consts; drift confirmed by running
  tools/module-bindings.py, then reverted — not this lane's hunk).
- Android and Windows lanes notified to verify their input→present paths
  the same way (assignment routing).

## Alpha bench pair (2026-12-18 ~14:00, assignment main-gpu-alpha-bench-1218-1)

The idle watcher is cancelled — benchmarks run on Alpha (192.168.100.122,
Ubuntu 26.04, 12 CPUs, exclusive flock /run/lock/ziran-benchmark.lock), per the
Alpha bench rules. Same interleaved before/after design as the Omega pair,
3 reps per cell, `python3 ~/pairs_alpha.py --reps 3`.

- **Cells**: before = host.c at 2856ff6a9 (harness fast box, pre-cadence
  unlock), after = 573bfae19 (adds 411287267's motion-tail unlock).
  Hosts built in a fresh Alpha clone at pinned commits: /tmp/a-host-before
  aa3f64dd85b189eb, /tmp/a-host-after 58b4820cc4750266; identical packages
  a-counter.zx 5d0cca45… (byte-equal to Omega's) and a-forms.zx 2dcbff2a….
  App pinned to the last CPU in the affinity set (commit 573bfae19 replaced
  the hardcoded "31" — Alpha's 12-CPU bench has no CPU 31).
- **Numbers** (medians over all clicks; load 1-min 2.22–2.57, Alpha's
  standing background tenants):
  counter warm clicks 4.17 → 3.93 ms (steady-state 3.4–5.2 ms both cells;
  first click of a session 26.9–27.4 ms in both cells after the first ever
  run's 59.9), counter cold 48.0/48.2 ms (unchanged), forms second click
  11.2–13.8 ms in both cells (after rep 1 is an outlier at 53.4/24.5;
  reps 2–3 match before at 46.6/11.2 and 43.5/11.6).
- **Conclusion**: matches Omega (counter 4.66/4.61, forms 17.13/19.36) —
  before ≈ after within noise, as expected for a synchronous-present input
  path; the cadence change only moves the motion tail. The Omega numbers are
  not a bench-box artifact.
- **Bench-host disclosure**: Alpha lacks libavif/libwebp/gdk-pixbuf dev
  packages (queued for the owner via admin popup), so the Alpha bench hosts
  replace `modules/avif/decode.c modules/avif/x11.c` with a two-line
  `x11_avif_prepare` stub in the private bench clone only (decoder
  registration is optional — runner.c:115 is the only reference). The shared
  Alpha bench checkout is untouched; the private clone lives at
  ~/ziran-gpuui-bench with the patch uncommitted.

## Scene retention wrap-up (2026-12-18 ~14:30, assignment main-gpu-alpha-bench-1218-1 part 2)

Main consolidated the lane set (feedback main-consolidate-1218-4): the GPU
thread moves to claude-ziran-neutral-isa-no-lua-ops-3. Wrap-up state:

- Landed-verified slice: examples/mui/main.tsx now carries a native Dialog
  section (open/Escape/reopen/Cancel/Save plus an "Also copy me" checkbox;
  tsc green; probe-verified open/close/reopen on the Xvfb host with correct
  pixels — tmp/ziran-bisect-1217/mui-after-open.png) and the GUI harness has a
  mui app + script (tests/benchmarks/gui/apps.json, run.py script_mui).
  script_mui's probe clicks were re-anchored to the button column (x=90) and
  the cancel probes to the measured button row (w/2+89 / w/2+178, h/2+51) —
  the previous x=width/2 clicks never touch the button (probe evidence:
  mui-scrolled.png). Needs one harness rerun by the receiver.
- Working-tree slice, compile-verified only: retained dialog scroll
  (src/ui/dialog.h, src/ui/dialog.c, src/zx/ui/view.c). DialogLayer records
  the overlay's paint range (dialog.c ui_dialog_layout marks paint_from
  before the backdrop append and paint_to after the scroll clamp); a wheel
  tick the layer consumed (scroll_target else-if branch) calls
  retain_dialog_scroll, which translates the layer's paint range + subtree
  nodes in place and presents through the existing retained path. The
  keyboard focus ring paints exactly one paint past the layer range when the
  surface is stable (update_frame computes DialogState.ring_paint), so the
  keyboard=1 case translates the ring too instead of bailing. Guards:
  laid_out, stable_surface, layout_sticky. NOT yet exercised: no tall-dialog
  probe ran (wrap-up stopped it); the receiver should verify `RET dialog`
  with the recipe below before trusting the path.
- Probe recipe (instrumented host, UPD/DRAW/RET stderr lines):
  1. Back up src/zx/ui/view.c + src/platform/x11/gpu_view.c to /tmp, add
     zx_bench_now() timing in update_frame plus fprintf lines "UPD refresh=…
     tree=… pass=… present=…" (pass = present0 − pass0), "RET doc/pan/port/
     dialog dy=", "DRAW result=… ms=…" at the end of draw_render in
     platform/x11/gpu_view.c.
  2. `make BUILD_DIR=work/web-switch/build work/web-switch/build/ziran-ui`,
     cp to build/gui/work/packages/<app>-current/ziran-ui.
  3. Package: `cd examples && BUILD_DIR=work/web-switch ../ziran build
     mui/main.tsx --target zx -o ../build/gui/work/packages/mui-current/
     mui-current.zx`.
  4. Probe scripts: tmp/ziran-bisect-1217/mui_dialog_probe.py (960×800,
     open/close costs + screenshots) and mui_dialog_tall.py (960×260, wheel
     inside the dialog — expects "RET dialog dy=" lines; corner 40×40 hash
     detects the modal backdrop; dialog open at dialogs=1 costs tree 0.01 ms,
     paints 143 vs 133, DRAW ~26–34 ms full-window raster on Xvfb/llvmpipe).
  5. RESTORE the two src files before committing (instrumentation must not
     land; the working tree is already restored — sha256 view.c 4d5b474… is
     the orig baseline and the committed file adds the feature hunks only).
- Evidence recorded this segment: MUI document wheel scroll already retains
  (RET doc dy=-48 per tick, tree 0.01 ms, 133 paints); the ~26–34 ms DRAW on
  Xvfb is llvmpipe full-window rasterization on the async zx-render thread,
  not scene rebuild. The dialog-open rebuild is the remaining unretained
  cost (Candidate C, not started). Alpha numbers for the synchronous-present
  pair are in the section above (before≈after within noise).
- Handoff: claude-ziran-neutral-isa-no-lua-ops-3 owns the retained-dialog
  verification, the Diary leg, dialog open/close retention (Candidate C),
  and the Alpha A/B for this slice. build/gui/work/packages/mui-current was
  wiped by a concurrent lane mid-probe (package dir gone at ~14:15), so the
  receiver must repackage; the bench private clone ~/ziran-gpuui-bench still
  holds the Alpha recipe (573bfae19 + avif-stub patch, /tmp/Makefile.bench).

## Commit prep notes (2026-12-18 ~02:00)

- The CHANGELOG web-switch entry and the reader.ts WASI stubs already landed
  via other lanes' commits (53fd43381 swept the changelog entry at 21:11;
  2bee7e993 took reader.ts at 22:24). Slice 1 keeps the C core + web C layer +
  the natives.ts viewSources hunk (staged via `git apply --cached`).
- tests/coverage/run.ts ZIRAN_ROOT hunk is the packages lane's — excluded.
  site/assets/gui-benchmarks.json + site/ui.html + site/examples.html are
  zx04's benchmark refresh — excluded. modules/* gitlink churn is other
  lanes' submodule state — excluded via explicit pathspecs.
- chain2 replaced by chain3 (prime pre-flight dropped; the coverage runner
  sets ZIRAN_ROOT itself). Serialized: compiler probe → mui → react → cui →
  make check.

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
