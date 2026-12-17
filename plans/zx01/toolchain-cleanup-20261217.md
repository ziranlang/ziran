# Toolchain cleanup — committed the closed lanes' uncommitted paths (2026-12-17)

Owner ask: make sure everything gets committed because cl-z makes mistakes; no
fallbacks. The shared tree's ~110 dirty paths were split into the lanes' coherent
slices, gates were run on the tree as a whole, and my slices landed as eight
commits. Gates green before the commits: `make check` (twice, the second after a
clang-format pass on build.c/inspect.c), coverage:typescript 2144/2144 (100%
inventory), coverage:javascript 256/256, coverage:lua 271/271 (100% inventory),
and `--target zx01` builds of diary (11.9 MB), breeze (62.4 MB) and practice
(45.3 MB).

## Commits per slice

- 29af5124a — Lua numeric-for bounds lower through the ziran/lua module:
  LUA_FOR_NUMBER opcode, runtime entry and byte-builder speculation removed
  (zx-runtime-no-js-lua-core-modules-2 + lua-c99-compatibility-2).
- fbc985355 — JavaScript RegExp linked to the bundled 16-bit PCRE2 module on
  every target: .gitmodules entry, src/pcre2.c/h wrapper, regexp.h rewrite,
  Makefile, build.c core list, module doc rows, coverage freeze updates. The
  modules/pcre2 gitlink and catalog.json stay with the republish lane
  (zx-runtime-no-js-lua-core-modules-2).
- ae316a275 — clang-format line breaking in c99/lower.c and typed.h
  (lua-c99-compatibility-2).
- 443ed5297 — object-spread TS coverage case narrows through Pick across a
  function boundary (typed-lowering lanes).
- 826e1e8b6 — trace compiler records mapping and method-call steps; batched
  groups rebind live mappings and call targets; loop worker events, JIT retire,
  LLVM loop-array input; zx_dispose_function frees the signature
  (zx-typed-core-continue).
- caf82bd02 — inspect --ops per-module wire-opcode histogram
  (zx-typed-core-continue, image-size measurement).
- 5105dfecb — dialog autofocus once per sync, document-mode accessibility with
  inert outside layers and portal=body surfacing, view transition types on UI
  frames, style walker skips framework-only properties
  (zx04-android-frame-bottlenecks-2-2 + shared UI host).
- bfe9b2fbf — changelog entries (PCRE2, WebGL 2 web renderer, batched
  compilation, colorsys), architecture/ui-components docs, site pages
  (cross-lane docs).

## Rename damage found and fixed (not parked, not committed as damage)

- CHANGELOG.md said "Readers reject ZX01 images" — restored the correct
  "Readers reject ZX04 images" inside bfe9b2fbf.
- tools/packages/tests/e2e.py replaced the legacy "ZX04" tag with "ZX01" inside
  the rejection loop, which would promise the accepted format and break the
  expect-fail check. Restored to the HEAD tuple; the file now matches HEAD, so
  it has no commit. Flagged to claude-ziran-zx01-republish.

## Parked patches

None. Every slice finished and passed the gates on the shared tree.

## What remains dirty and whose it is

- claude-ziran-zx-shared-gpu-ui-4 (web switch): src/platform/web/* (incl.
  untracked inspect.c, semantics.c/ts, ui.h), src/zx/ui/*, tools/web/*,
  tests/ui/*, tests/coverage/{mui,react,components,cui}/*,
  examples/account-forms/showcase.css.
- glm-ziran-benchmarks-full-and-gui: tests/benchmarks/* (incl. untracked gui/),
  site/benchmarks.html, site/assets/core-results.json, scripts/site_coverage.py,
  plans/zx01/suites/core.json.
- claude-ziran-zx01-republish: tools/packages/* (only e2e.py was listed to me —
  reverted to HEAD), modules/catalog.json, modules/print and the untracked
  modules/{pcre2,pdf,libvterm} checkouts it should register.
- Untracked leftovers not in any commit: showcase/ (a separate "Built with
  Ziran" gallery repository cloned into the tree — its own repo, not ziran
  content), .wrangler/ (site tooling scratch), work/ (private lane build dirs).
