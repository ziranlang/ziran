# Site wording: languages, not frontends — 2026-12-17

Owner request (via coordinator): public ziran-lang.org pages and their
generators say "language"/"languages" instead of "frontend"/"frontends";
keep "frontend" only where it names the compiler stage in compiler-internal
docs.

## Landed

- Commit `0a887f274` "Say languages, not frontends, on public pages"
  (parent `5a22a87f6`), pushed to `master` as `0a887f274:master`. 68 files,
  +206/−199.
- Deployed to Cloudflare Pages project `ziran`, branch `master`,
  deployment `00f36d5a` (https://00f36d5a.ziran-bwc.pages.dev). Live
  `/core` and `/coverage` sha256-verified byte-identical to the staged
  committed files.

## What changed

Generators: `scripts/site_coverage.py` (suite titles "C99 language" etc.,
"All six languages use the C99 modules", coverage group `Languages` with
legacy `#frontends` anchor alias kept, "Language and runtime" column, guide
links), `scripts/site_core.py` ("Verified in all 6 languages" pill),
`scripts/site_docs.py` (c99 description), `scripts/site_zx_figures.py`
("Languages" stage label), `scripts/coverage_method.html`, plus
`tests/coverage/standards/formats.py` execution labels for future suite
reports. Docs sources: `docs/{architecture,c99,java,libgdx,packaging,python,typescript}.md`,
`README.md`, `site/README.md`. Static pages: `site/docs.html` hub cards,
`site/ui.html` meta, `site/zx.html` + `site/assets/zx.js` stage text
(`?v=f92c0f062fe2`). Regenerated: `site/coverage.html` + 20 suite pages,
`site/core.html` + 21 module pages, `site/docs.html` + 8 doc pages. The
docs render also synced committed-state staleness in `site/docs/c99.html`
(memory model from `24a7ed226`) and `site/docs/zx.html` figure bytes
(34→31, 04→01).

## Checks

- `scripts/site_links.py`: 0 broken (repo tree and deploy staging:
  256 pages, 30382 local links).
- Prettier passes on all touched HTML/JS.
- Headless Chromium (env scrubbed, loopback HTTP): 10 pages × 390/1440 ×
  light/dark — zero console errors, no horizontal overflow, per-page
  assertions pass (language tab bars switch, coverage `Languages` chip
  filters, legacy `#frontends` anchor present, verified pill wording,
  zx stage switcher, ui meta).

## Remaining "frontend" hits in site output, with reasons

- `site/coverage.html` `span id="frontends"`: deliberate alias so old
  `#frontends` fragment links still resolve (site_links validates it).
- `src/compiler/frontend.h` paths and links in receipts across coverage
  pages, `assets/behavior.json`, `assets/android-coverage.json`: pinned
  measurement receipts name real compiler source files.
- `"frontends": [...]` keys in embedded pinned reports: machine-readable
  report schema; renaming would invalidate frozen reports.
- `execution: "TypeScript frontend / …"` in csv/tsv/commonmark/gfm pages:
  frozen measurement metadata. Label source (`formats.py`) is fixed in
  this commit, so the next re-measurement of those suites publishes the
  new wording.
- `site/docs/compiler-cache.html`: names the compiler's `frontend` cache
  directory.
- `site/docs/zx.html`: renders `plans/zx/image.md` (compiler-internal
  spec, carve-out per instructions).

## Notes for other lanes

- `git commit -- <paths>` commits the *worktree* content of the named
  paths and silently discards staged hunks for those paths. The first
  commit (`54832dacd`) swept in three foreign hunks that way (PCRE2
  capture paths in `site_coverage.py`, the WebGL/browser scene paragraph
  in `docs/architecture.md`, the `syntax.js` `?v=` bump in `site/ui.html`);
  the commit was amended to `0a887f274` with those files rebuilt as
  HEAD + own hunks. The foreign hunks remain uncommitted in the worktree.
- Deploy staging: `git archive HEAD site` + ignored outputs
  (`cui/mui/examples` html, runtime bundles, `syntax.js`) fetched from
  live production and hash-recorded in the deploy manifest. Local
  untracked gallery HTML has drifted from production (163 pages) — those
  local bytes were NOT deployed; production continuity kept with live
  bytes. `assets/syntax.js` matches live (`f59475ff7be2…`), so tracked
  pages' `?v=` refs resolve.
