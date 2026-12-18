# Windows native window provider over the shared GLES3 renderer

**Goal.** The same unchanged `.zx` image opens a real Win32 window on
Windows and draws through the shared GPU renderer that Linux already uses.
One window provider, one renderer, one scene path; no WebView, no second
widget tree, no Direct2D fork of the drawing code.

## Where things stand

- `src/platform/gpu/renderer.c` is the platform-neutral GLES3 renderer
  (711 lines: shaders, scene, damage, `GpuRenderHost` callbacks for
  `three()`, `buffer_age`, `damage_region`).
- `src/platform/x11/gpu.c` (191 lines) is the only host glue: GLX context,
  swap, and the `GpuRenderHost` forwarding to the shared renderer.
  `x11/gpu_text.c` caches rendered text masks as `GpuImage`s.
- `src/platform/windows/` has files, process, environment, clipboard and
  the provider DLL ABI (`providers.h`) — but no window, no GL, no input.
- `driver_native` still refuses graphical Windows builds with
  `the Windows target requires a native window provider`.

The plan replaces the Direct2D direction in
[2026-12-15-windows-zx-ui.md](2026-12-15-windows-zx-ui.md) section 4:
ANGLE gives GLES3 on D3D11, so `src/platform/gpu/` compiles for Windows
unchanged and both targets run identical drawing code.

## Slices

1. **Window and EGL surface.** Win32 provider under
   `src/platform/windows/window.c` + `gpu_egl.c`: HWND, message loop,
   per-monitor-DPI awareness, `platform_poll` deadlines and wakeups;
   ANGLE `libEGL.dll`/`libGLESv2.dll` (pinned SHA-256, fetched beside the
   toolchain by `tests/windows/toolchain.py`, documented in
   docs/windows.md); EGL context on the HWND, swap with
   `EGL_BUFFER_AGE_EXT`, forwarding `buffer_age` and `damage_region` into
   the shared renderer exactly like `x11/gpu.c`. Select the Windows UI
   sources and system libs only for graphical builds
   (`src/compiler/build.c`), leaving headless tools display-free.
2. **Renderer bring-up.** Compile `src/platform/gpu/*` for Windows with
   `GLES3/gl3.h` resolved to ANGLE's headers. The scene, damage and
   three-snapshot code stay untouched. Bounded pixel comparison of a
   fixture scene against the Linux baseline under Wine on a private
   display, stated as Wine-observed (ANGLE → D3D11 → Wine's D3D11),
   never as real-Windows rendering.
3. **Input and text input.** Pointer (move/down/up/wheel with
   DPI-correct physical pixels), keyboard (vkey → shared key events),
   focus, resize, close → shared platform events; `src/ui/text_input.h`
   over `WM_CHAR`/`WM_IME_*` with composition underlined segments,
   caret owned by the shared UI as on X11.
4. **Fonts and text.** DirectWrite font matching for the roles
   `X11TextFont` fills today, glyph masks rasterized grayscale into the
   existing mask cache (`GpuImage` upload), measurement and drawing from
   the same font and DPI. ClearType stays out until the grayscale path
   is verified; wire `text_field` through the same masks.
5. **Wiring and gates.** `--target native` and the ZX runner both open
   windows on Windows; `tests/windows/` grows an image-first build plus
   bounded GUI checks (window appears, click advances a counter,
   close exits cleanly) driven headlessly like the rest of the suite;
   docs/windows.md records the ANGLE fetch and the Wine-vs-real-Windows
   distinction.

## Rules carried over

Keep everything behind `src/platform.h` and the provider boundary; the
host knows scenes, not applications. Reusable C99 API work that is not
Win32-specific stays in shared code. Commit per slice, each slice keeps
`make check`, `make windows` and the Wine suite green, and GUI tests
never touch the real desktop (private displays only).

## Acceptance checks

- [ ] Counter image builds once; `ziran-compile.exe build counter.zx
      --target native` opens a window on Windows and on Wine; click `+1`
      twice → `count: 2`, outside clicks ignored, resize/cover/expose
      redraw correctly, clean close.
- [ ] Fixture scene pixels match the Linux renderer within a stated
      tolerance under Wine; differences named, not averaged away.
- [ ] Text renders with correct shaping for the Latin range, IME
      composition visible, DPI 100% and 150% layouts correct.
- [ ] Linux behavior unchanged: `make check`, GUI benchmark suites, and
      the X11 damage/buffer-age path untouched by the Windows slices.
- [ ] The old plan's Direct2D section is retired in its file once this
      plan's slice 1 lands.

## Slice report — 2026-12-18

**Landed.** Slices 1-4 (12845f3a6, 7093b077c+f7eef3cb5, 92f757f14,
b2e90b2fe) were absorbed into the rev-2 landing (b5f1ddaf2); slice 5 is
pushed as 181bc2fd9: the graphical runner (WINDOWS_UI_HOST mirrors
build.c's driver_ui_core_sources under the runner's ZIRAN_UI prepare),
toolchain.py --cross ANGLE provisioning through .angle-cross.stamp,
tests/windows/gui.py headless checks for both flavors (window, posted
clicks, ignored outside click, resize, cover/uncover, WM_CLOSE; input
only as window messages, pixels only from a private X server's root),
WM_PAINT → PlatformExpose parity, run.py staging of the ANGLE runtime
DLLs plus file-based output capture, and driver capture windows so the
pixel checks never race the cover or WM_CLOSE.

**Gate on the export (committed-state) build.** make windows ✓; pixels.py
✓ (ANGLE/D3D11 fixture within stated bounds); gui.py ✓ both flavors after
one more fix — the suite caught slice 4's landed fonts.c regression:
NATURAL rendering reports coverage through the ClearType 3x1 texture, so
rasterizing into the 1x1 alias texture returned empty bounds and no
glyph ink ever reached the label; slice 5 averages the three subpixel
bytes into one grayscale byte. The committed-state gate caught it; the
worktree build still carried the uncommitted fix and looked green.

**CLI suite (run.py) blocked outside this lane.** Every step passes
through the relocated-package launch; providers.py's first step dies
with `ZX01 invalid table index at byte 312` — the committed compiler's
self-verification rejecting its own provider image. Same class as
windows.yml CI 7595/7599 (byte 12004 on examples/core/app), attributed
by the zx01 lane as compiler-realm; this lane's files are inert for it
(runner.c is `#ifdef ZIRAN_UI`-guarded; fixture images byte-identical
from both compilers). Rerun once the compiler table fix lands.

**Wine pipe trap root-caused.** The CLI suite hung 240 s at the first
`--call` because the first graphical process in a fresh prefix makes
Wine spawn explorer.exe /desktop, which inherits that process's pipe
handles and never closes them; run.py now captures through files, as
gui.py already did. Verified by pipe-inode holder dump.

**Input-wake verification (main-gpu-input-wake-1218-1).** Measured on
Xvfb with an XTEST click and an in-process XGetImage box sampler, Wine's
GetTickCount domain calibrated through a stamped motion:
XTest→WM_LBUTTONDOWN ±2 ms — the message pump is event-driven
(MsgWaitForMultipleObjectsEx wakes on input; no poll grid);
down→eglSwapBuffers return 1-5 ms — when idle, committed host.c draws in
the same iteration (idle leaves next_frame stale-past). Clicks carry no
PlatformWake on either platform, so a click arriving mid-cadence waits
out the remainder of the 16 ms tick; the GPU/UI lane's uncommitted
host.c change (zeroing on `event & ~PlatformMove`) covers that case and
is theirs to land. Glyph-visible latency totals 15-32 ms; the residual
13-32 ms is Wine's D3D11→X11 present pacing after eglSwapBuffers
returns — outside app code, identical for both flavors, unchanged by
eglSwapInterval 0 vs 1 (x11/gpu.c and windows/gpu.c both set interval 1,
so the present path is at parity). Probe: work/windows/tmp/latency.

## Slice 6 report — 2026-12-18

**Windows data host landed.** Commit 0df671f54 (pushed to master, parent
c5113d358): the `-DZIRAN_NO_SCALAR_DATA` stand-in is gone. SQLite 3.52.0 is
pinned into the toolchain the same way as ANGLE — `sqlite3.h` from the
amalgamation archive into the GCC include path, an import library dlltool
builds from the export list shipped in the `sqlite-dll-win-x64` archive, the
runtime DLL into `sqlite/` for the suites to stage, and the same pair into
the MinGW sysroot for the cross build. The runner link and the compiler's
Windows UI source list add `data.c` and `-lsqlite3`; run.py/gui.py/pixels.py
stage `sqlite3.dll` beside the ANGLE runtime.

**Fix found by the gates:** the compiler's native UI link never emitted
`-lsqlite3` — `driver_ui_libraries` is gated `ui_host && !d->windows`
(build.c:750), so Windows UI apps listed their libraries inline and SQLite
was missing from that list. gui.py's native fixture caught it as undefined
`sqlite3_*` references; the fix adds `-lsqlite3` to the inline list.

**Two test-design traps, product correct:** data-host namespaces are
validated by `valid_app_id` (`[A-Za-z0-9._-]` segments; rejected namespaces
fail with "cannot open data" and no mkdir attempt), so the suite stores
under `suite` and keeps Unicode in values, plus a negative test for the
rejected namespace. And Wine replaces the inherited `APPDATA` with the
prefix profile (`C:\users\<user>\AppData\Roaming`, verified with `wine cmd
/c echo %APPDATA%`), so the suite asserts the database at
`drive_c/users/*/AppData/Roaming/ziran/suite/data.db` — the fresh prefix
per suite run keeps stores isolated.

**Gates, all on the export (committed-state) build of 0df671f54:** make
windows ✓; pixels.py ✓; gui.py ✓ both flavors (native + runner); run.py ✓
through the data-host block and every step before providers (string and
int32 round-trips across processes, int32 range rejection, namespace
validation, DB location). Two attributed failures, both pre-existing on
origin master and outside this slice:

- providers.py:56 expects `entry['ui'] = true` to fail the launch; the
  Windows graphical runner is built `-DZIRAN_UI`, so main.c takes the
  `#ifdef ZIRAN_UI` branch and never applies `providers.needs_view`
  (main.c:293-297). The expectation has never run on Windows before —
  zx01's table-index fix just landed, and every earlier suite died at
  provider encode (slice 5 report). Provider/main.c realm.
- make check (export) fails `bindings:check`: modules/app/links.d.ts and
  modules/react/index.d.ts are stale — the committed compiler now emits
  typed declarations (`{ describeLinks: string; ... }`) where the module
  pins still carry `any`. That is the zx03 named-type restoration arc;
  regenerating module bindings is owed there. Zero inputs to bindings
  output changed in this commit.

**Shared-checkout hazard, for the coordinator:** another lane staged
deletions of this lane's files in the shared index mid-session
(`tests/windows/gui.c`, `gui.py`, `counter/`, `src/platform/windows/
runner.c` show `D` staged while the files exist untracked on disk).
Temp-index commits are immune, but the shared index is live state someone
should reconcile.

CI: pushed, not checked yet. Next in this lane: watch windows.yml, then
the Windows image/SVG/3D provider work or whatever the coordinator
prioritizes.

## 2026-12-18 afternoon: images land; Diary blocked by the cohort wave

Part 1 landed as bbdf232c1 (needs_view on the graphical runner). CI on it
inherits failures from f0bb37e86 (Core module checks, Windows hosts/wine,
package) — not introduced here.

Images/providers (be94186fe, this landing): WIC raster decode honoring
decode_edge, D2D software SVG raster, content-identity caches, layout
measure from encoded headers; native target now fails named only for
AVIF/3D; runner links d2d1/windowscodecs/ole32. Wine-observed proof
(private display :99): 768x768 PNG through WIC renders pixel-clean with
12px radius; inline SVG circle fill + stroke ring pixel-perfect through
D2D; text fine. Raster bundling needs a TSX asset import (src strings
resolve bundled resources only).

Diary as a Windows window is blocked at four cohort-wave layers, none
Windows-specific; reported to main (win-gui-progress-1218-images-blocked):
registry serves ZX04 module images at pins (update/install dead
system-wide); checker rejects yesterday-valid app code (diary
records.ts:597 union-index TS7053, printing panel.tsx:333 textarea value
TS2322 — routed to the TS lane); pinned module C is 3-arg zxv_export vs
today's 2-arg headers; regenerated .d.ts views are untyped stubs. Local
snapshot rig (work/windows/tmp/diary-snap, yesterday's typed views over
today's module sources) gets past TS but hits the 2-arg C wall in the
resolution-cache materialization — nothing bridges until republish.

Wine prefix PATH facts (for future Windows-side tooling): wine children
get PATH from the prefix registry (HKLM + HKCU Environment), never the
caller's unix PATH; `wine reg add HKCU\Environment /v PATH /f` puts git
(PortableGit) and w64devkit bins on the in-Wine search for git/curl/gcc
spawns. The registry curl dependency is the same ZX04 wall.

## 2026-12-18 late: export gate passed; be94186fe + plan pushed

Shared-index landing of be94186fe plus this plan (7e07d7ad6) went through
clean: 1298a4525..7e07d7ad6 on origin/master, no rejection. Export gate
on the committed tree: archive-gate.sh be94186fe, make windows into
work/windows/archive/build (runner link carries -ld2d1 -lwindowscodecs
-lole32), then both suites from the export tree. CLI (run.py): full pass
— contracts, check/imports/declarations/encode/inspect/LLVM emission/
run/native GCC/parallel/relocated package/Unicode/errors. GUI (gui.py):
"GUI checks passed (Wine-observed) for: native, runner"; expose frames
pixel-identical (0 beyond tolerance, worst delta 0).

Runbook notes: run.py needs --cc/--clang pointed at the toolchain
binaries when invoked by hand (bare `gcc.exe` does not resolve under
Wine's ShellExecute; the suite dies instantly at `gcc --version`);
gui.py sets CC itself. Smoke screenshots (capture3.png, capture4-crop.png
under work/windows/tmp/imgcheck/, both viewed before sending) went to the
owner thread via send_image. The coordinator report could not queue — no
live `main` target at report time — so this section plus the session
summary is the landing record; Diary stays held until the app side is
unblocked, then runs immediately under Wine.

## 2026-12-18 CI fixes and the checker gap

CI on the landing wave (assignment item 1, windows.yml is mine):

- windows.yml run 7645 job 9616: `--cross` wrote ANGLE headers into the
  read-only system mingw sysroot (EROFS) → f842eb6e5 moved the overlay to
  CACHE_HOME (cache-local sysroot, dlltool-built import libraries) and the
  Makefile adds its include/lib paths. Docs updated in the same commit.
- Wine job 9646 on f842eb6e5: cache split-brain — CI sets XDG_CACHE_HOME,
  the stamp wrote `.cache/...` while the link read `cache/...`. Fixed by
  74e165f01 (toolchain.cache_home() mirrors the Makefile's CACHE_HOME).
- Gate5 at 0464947f6 (NULL-lock SDK fix): export tree → make windows →
  run.py --cc/--clang → gui.py, full pass.
- verify job 9644 on f842eb6e5 failed OUTSIDE my lane:
  site_core_api.mjs dies on "Unresolved export
  app/links.installedLinksEndpoints" (site step, Python traceback in
  site_core.py line 608). Not Windows-side; belongs to the site/package
  lane.

Item 2 (examples under Wine): counter, account-forms, core-app, mui images
build under Wine from the main checkout (SDK resolution works after
0464947f6; probes react-only/mui-only now pass `check` with the fixed
compiler). examples/react was blocked on EVERY host: the react module's
rev-2 descriptor regeneration (f70e729) prints `component` as
`(arg0: any): any`, and jsx() in check_expression.c rejected any-typed
tags. Fixed in the compiler, not the module: a dynamic tag is a component
with unchecked props (TS behavior), a non-callable tag reports TS2604
(verified against typescript-reference). Landed as 602761adc with
positive+negative coverage in coverage/typescript (syntax.ts); local
probes: positive checks+TS-accepts, negative TS2604 in both, react
example checks clean with ZIRAN_ROOT. Gate6 (archive-gate.sh 602761adc →
make windows → run.py → gui.py) validates the push before it happens.

Registry note for the coordinator: the mui-graph package at latest still
serves a stale ZX04 image ("invalid ZX01 package image header" during
wine-side install) — worked around via complete local [links] closure in
examples/mui/ziran.local.toml; registry content is package-lane
territory.

## Handoff to claude-ziran-ts-typed-compile (consolidation main-consolidate-1218-5)

Correction to the section above: gate5 (0464947f6) and gate6 (602761adc)
did NOT pass — both died at the ziran-run.exe link on `undefined
reference to bundle_fatal` after 1f67f993c made it weak; the trailing
`echo` in the gate chain masked the make failure as task exit 0. Fixed
in 384bf3166: MinGW ld resolves nothing against a weak definition (probe:
a same-object weak definition + call still fails), so bundle_fatal is
weak only off PE-COFF; on Windows the strong symbol stays and a package
definition joining the link is a clean duplicate error.

Gate7 at 384bf3166, full chain from the committed tree, all green:
export → make windows (ziran-compile.exe + ziran-run.exe both built) →
run.py → "Windows CLI: check, imports, declarations, encode, inspect,
LLVM emission, run, native GCC, parallel compilation, relocated package,
Unicode and errors passed", contract tests passed → gui.py "GUI checks
passed (Wine-observed) for: native, runner", expose frames 0 pixels
beyond tolerance. Log: work/windows/tmp/gate7-export.log (build) and
gate7-runpy.log (suites).

Runbook correction: run.py --cc/--clang must point at
~/.cache/ziran/windows-toolchain/{w64devkit/bin/gcc.exe,llvm/bin/clang.exe}
— work/windows/archive/toolchain does not exist (that bad path cost one
failed attempt), --toolchain defaults are right, and TMPDIR should land
on /mnt/storage while /tmp is full (see below).

State handed over: local commits 602761adc (JSX dynamic-tag checker fix
unblocking examples/react on every host, TS2604-matched with coverage),
ff3bee07e + this commit (plan), 384bf3166 (PE link fix) — pushed after
this note. NOT started: the five-example pixel comparison
(work/windows/tmp/examples-check.py is written, unrun), the react image
build under Wine with the fixed compiler, and the provider-gap fixes
that comparison may surface. CI: wine job 9669 (74e165f01) pending on a
runner; runs queued behind it will supersede. /tmp is at 100% from
non-lane leftovers (jungle-*, breeze-task-inspect, site-wording —
owners should clean); I removed only my own scratch.

Diary stays held until the app side unblocks; then run it under Wine as
before. Registry note stands: mui-graph at latest serves a stale ZX04
image; examples/mui works via complete local [links] closure.
