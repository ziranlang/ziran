# /ui framework chooser — 2026-12-17

Owner: rebuild ziran-lang.org/ui as THE place to pick a UI framework. Consolidate the
frameworks the coverage live examples already show; much less text; beautiful in light
and dark at 390 and 1440 px.

## Plan

1. `scripts/site_ui.py` (new generator) renders `site/ui.html`:
   - Hero: one line. Chooser: one card per suite in the coverage UI group
     (React, React DOM, React Native, MUI, CUI, Three.js, LÖVE, Tkinter, xterm.js,
     libGDX, raylib, raygui, Direct2D, HTML, CSS), each with name, scope, pass ring
     and Passed/Failing/Untested from `read_snapshot` + `catalog_counts` — the same
     data /coverage shows.
   - Cards act as one tablist; the selected framework's detail panel below shows its
     live preview (same `data-view`/`data-runtime` runtimes the existing pages pin,
     parsed from the freshly built `/examples/*`, `/mui`, `/cui` pages), a short
     multi-language code sample in the per-block tab bar, links to its live gallery,
     component pages and `/coverage/<suite>`, and the long scope collapsed in
     `<details>`.
   - Slim built-ins strip (modules/ui components, icons, Material theme) replaces the
     old text sections. No duplicate lists: coverage stays the full inventory, /mui and
     /cui stay the per-component galleries; /ui links to all of them and they already
     link back through the shared header and "Test results" links.
2. `site/assets/ui.js` (new, tracked): chooser keyboard support (roving tabindex,
   arrows/Home/End), deep-link `#<suite>`, per-framework preview mounting on demand
   (reuses `mount()` from `assets/gallery.js`), reset, and the code-tab behavior with
   the shared `ziran-example-language` memory.
3. Wire `site_ui.build()` into `scripts/site_assets.py` after the gallery builds.
4. Verify: `python3 scripts/site_links.py` 0 broken; headless Chromium (private env,
   DISPLAY etc. unset) at 390 and 1440, both themes: zero console errors, keyboard
   chooser, no horizontal overflow, previews actually render.
5. Commit only: scripts/site_ui.py, scripts/site_assets.py, site/assets/ui.js,
   site/ui.html, this plan. Push. Deploy committed state (`git archive HEAD site` +
   runtime outputs sha-verified from live) with wrangler; verify live sha256 for /ui.

## Guardrails

- Other lanes' uncommitted work stays untouched (src/platform/web, tools/web,
  scripts/site_coverage.py dirty hunks, site/benchmarks.html, site/assets/core-results.json).
- No /zx, /docs/zx, /benchmarks changes. Generators only; no hand-edited HTML.

## Report (2026-12-17)

- Committed ec0056dc2 (the five files above), pushed; `scripts/site_links.py`: 0 broken
  (repo and staging).
- Verified in private headless Chromium with the desktop env unset, 390 and 1440 px,
  light and dark: zero console errors, arrow-key chooser, no horizontal overflow,
  React and MUI previews render, code tabs switch, `#mui` deep link opens.
- Deployed committed state: staging = `git archive HEAD site` + ignored outputs,
  every copied file sha-checked against production (runtimes matched; the mui/cui/
  examples HTML on production are the same bytes plus Cloudflare's injected analytics
  beacon, so the tree copies shipped; zx/benchmarks' untracked assets took production
  bytes). Deployment `035197a7`; live `https://ziran-lang.org/ui` sha256 equals the
  committed `site/ui.html` and previews render on production with no console errors.

### SRI preview follow-up (same day)

- Same-build staging shipped twice (`bceedae3`, then `ea848195` after pinning
  runtimes back to the last-good bytes for mui/cui/raylib): commits `af1a9a16e`,
  `5160c7f19` (on origin/master). Live `/ui` sha equals the committed page
  (`4042acf2e425…`); all 15 cards render in headless sweeps (8 live previews,
  7 measurement panels), zero console errors.
- Root cause of the residual flip-flopping on /mui and /examples/react|three:
  interleaved sibling deployments plus immutable-cached stale variants
  (observed a foreign loader pin `4cb9d219c659…` never deployed from here;
  an old URL served bytes that matched no pin). Purge needs a token with the
  Cache Purge scope — refused with the wrangler OAuth token (code 10000).
  Curl refills heal each variant; the durable fix is content-addressed asset
  paths, deferred because a full clean rebuild is impossible while the
  compiler lane's in-flight work breaks the wasm embeds.
- Realpath fixes committed in site_gallery/site_mui/site_cui so generator
  previews resolve imports from the real TMPDIR path.

### ziran/lua six-language examples (fc36235b0, pushed)

- Generated `entries/lua_lua/` from a new `specs_extended.py` case block
  (numbers pass; decimal, signed, hex, fraction, exponent and padded text),
  verified all six frontends green with clean-master binaries
  (`/tmp/ziran-clean/build`, wrapper `BUILD_DIR` override; the worktree
  compiler mid-WIP emits "ZX01 invalid register" for every Python compile).
- Dropped the phantom `ziran/pdf` evidence row: that module is an untracked
  working-tree checkout with no `.gitmodules`/catalog registration, so the
  shared structural check ("Stale module-libraries inventory: pdf/pdf") can
  never pass while the row exists. `report.py` re-adds it locally from its
  folder census — it will keep coming back until the pdf lane registers the
  checkout or removes it.
- Verified the structural gates pass (full catalog + core-only).
- Still red upstream, owned elsewhere: `site:core` render raises "Update
  worked examples and API notes: {'pcre2'}" — the pcre2 lane registered the
  catalog role (5d9406dea) but has not landed its worked example; the module
  exposes no entries yet. core.yml verify goes green only after that lands.
  The /core redeploy is therefore not shippable from this lane.

## /ui chooser landed (2026-12-17 late)

- /ui rebuilt as a plain switcher: 15 cards (label + scope line), panel = live
  preview (8 frameworks), language-tabbed code sample, more-examples and
  component links, pinned upstream version chip. All coverage material removed
  (rings, counts, percentages, Test results links, About this measurement);
  site_ui.py no longer reads site_coverage.
- Rebuilding the gallery chain from the current tree reproduced the broken
  runtimes again ("root UI element must be window" on mui/cui, ResizeObserver
  crash on raylib/raygui) — a regression in landed compiler work, not just WIP.
  Restored the last-good runtime bytes (verified against the live immutable
  URLs: mui 32cb6c2a97a3, cui 3d5da74da5e6, raylib-ts 5c9ab15874ca,
  raygui-ts a9ce897ba651) and regenerated pages pin them. The owning lane
  needs to fix gallery compilation before the next full site_assets run.
- Local sweep: 15 cards clean (8 render live previews, 7 static panels),
  9 gallery pages render with ready iframes, zero console errors.
  Screenshots checked at 1440 and 390.

## Docs orphans + PDF drop (2026-12-17 late)

- Landed the orphaned docs lane output as 2bee7e993: all 18 docs pages
  regenerated from the committed compact generator (site_links: 30351 local
  links, 0 broken; Chromium render check clean) plus src/zx/reader.ts WASI
  stubs (clock_time_get/environ) — committed before the later routing note;
  additive and safe for the web-switch lane to build on.
- Deployed committed state as 66d4c88d (wrangler pages deploy, branch
  master). Live hash checks OK via pretty URLs and pinned asset URLs for
  ui.html, docs.html, docs/* and the restored mui/cui/raylib/raygui runtimes.
- Custom-domain asset cache oscillates stale objects (SRI digest failures for
  react/three/mui preview runtimes) while Cloudflare's post-deploy
  invalidation converges; the deployment host (66d4c88d.ziran-bwc.pages.dev)
  is fully green including react/three. purge_cache is not available on the
  deploy token; it self-heals, or anyone with Cache Purge can clear it now.
- ZX01 spec PDF item dropped per main-ui-drop-pdf-1217-1; the spec lane owns
  scripts/site_zx.py. Left in the tree for them, uncommitted: the print/PDF
  build in scripts/site_zx.py (build_sections + PRINT_HEADER + render_pdf,
  zx01-print.html rendered via node scripts/zx_pdf.mjs — A4, printBackground,
  footer page numbers; 9-page 281 KB draft produced), print CSS in
  site/assets/zx01.css, beforeprint expansion in site/assets/zx01.js, new
  scripts/zx_pdf.mjs, and untracked site/zx01-specification.pdf. site/zx.html
  restored to HEAD so deploys stay clean.

## Live-only cards (main-ui-live-only-1217-1)

- /ui now lists only frameworks whose live example actually renders:
  react, mui, cui, three, love, xterm, raylib, raygui. React DOM, React
  Native, Tkinter, libGDX, Direct2D, HTML and CSS are gone until they have
  a running example on the page.
- Enforcement lives in site_ui.build(): live_frameworks() serves the built
  site, loads every PREVIEW_PAGES candidate in headless Chromium
  (scripts/ui_preview_check.mjs) and waits for its preview iframe to report
  ready. Only READY frameworks become cards, so a card cannot exist without
  a live example, and a dead preview drops its own card at build time.
- Local click-through: all 8 cards render their previews, zero console
  errors; screenshots checked at 1440 and 390.
