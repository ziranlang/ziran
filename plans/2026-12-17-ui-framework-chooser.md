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
