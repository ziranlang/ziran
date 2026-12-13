# Ziran website

Maintained sources for https://ziran-lang.org/. Deployed to the Cloudflare
Pages project `ziran` from this directory.

## Pages

- `index.html`, `get-started.html`, `examples.html`, `ui.html`: hand-written
  pages. Every command, code sample and printed output on them was verified
  with this checkout's `./ziran`.
- `coverage.html`: C, CSS, JavaScript, TypeScript, HTML, Lua, LÖVE, React, MUI and CUI coverage statistics and diagrams,
  followed by source evidence and searchable feature matrices. Each suite keeps
  its own measurement time. Each version links to the pinned source used for
  that inventory. The embedded reports are saved local results. A feature counts
  as exercised whether its cases pass or fail.
  Material UI test evidence lives at `/coverage#mui-evidence`. Older links to
  `/coverage#mui` and `/coverage#mui/Button` open the standalone library.

  Update a suite's chart, cases, source hashes and searchable matrix together:

      python3 scripts/site_coverage.py capture css --output /tmp/ziran-css-inputs.json
      npm run coverage:css -- --output /tmp/ziran-css.json
      python3 scripts/site_coverage.py update --report /tmp/ziran-css.json --inputs /tmp/ziran-css-inputs.json
      npx prettier --write site/coverage.html

  For JavaScript, use `javascript` and `coverage:javascript`. This uses a bounded
  Test262 sample on the C ZX interpreter, native executable and portable
  interpreter. The denominator is eligible Test262 files, not ECMAScript
  features; excluded files, unsampled cases and unresolved references remain
  explicit. JavaScript reports embed source hashes validated around artifact
  freeze, plus unchanged tool/runtime/header hashes, so subsequent checkout
  edits do not invalidate that measured snapshot. See [the coverage workflow](../tests/coverage/README.md#javascript--test262).
  For React and Material UI, use `react` and `mui` with `coverage:react` and
  `coverage:mui`. Both compare the pinned packages and ZX views in headless
  Chromium. Set `CHROMIUM` when the executable is outside PATH.
  For the public CUI binding, use `cui` and `coverage:cui` with Emscripten and
  headless Chromium. The report includes the Ziran host and CUI source hashes.
  Use `c` and `coverage:c` for the C99 frontend. Use `love` and `coverage:love` for the separate LÖVE API suite, which requires each case to pass on both native Lua/C and browser C/Wasm (requires native audio/graphics development packages, private Xvfb, Emscripten and Chromium). The updater rejects reports
  whose captured inputs changed during measurement, preserves the other suites,
  and records local modifications without linking them as committed source.
  Commit, push and deploy the refreshed page; pushing compiler changes alone
  does not update this saved snapshot.
- `/mui` is the Material UI index. Each category and component has a separate
  page under `/mui/`. Use `/mui/theme` to preview and export the shared theme.
  `scripts/site_mui.py` generates these pages from the templates and component
  notes under `scripts/mui/`. Each entry in `components.json` assigns a component
  to a working example in `examples/material-gallery/`. The same TSX supplies the
  preview and source panel. `site/assets/mui-preview.css` supplies the shared
  preview styles. The downloadable stylesheet includes the selected theme.
- `modules.html` serves the inventory at `/modules` with category and implementation
  filters. Each row's `module-category` cell supplies its category to the filter.
  `/modules#post-quantum` selects Cryptography. The inventory table switches to
  its `security-cell` columns for this category. Archived packages remain searchable
  and have an Archived state in the implementation filter.
  Both Coverage pages share `assets/coverage.css`; their
  page scripts are `assets/coverage.js` and `assets/coverage-modules.js`.
- `benchmarks.html` has separate tabs for [LÖVE](../tests/benchmarks/love/README.md),
  [React Native on Android](../tests/benchmarks/react-native/README.md) and
  [WASM-4 in Chromium](../tests/benchmarks/wasm4/README.md). Use `?compare=love`,
  `?compare=react-native` or `?compare=wasm4` to link to a comparison. Each suite
  documents its build and measurement procedure. Replace only that suite’s complete
  `assets/<suite>-benchmarks.json` report and update its pinned source links when
  the workload, module or runner changes. The page computes medians from individual samples.
- `docs.html` plus `docs/*.html`: rendered from the repository `docs/` by
  `python3 scripts/site_docs.py`. Links to other rendered guides stay on the
  site; links to repository files retain their complete Gitea source paths.

## Checks

- Run `python3 scripts/site_assets.py` before previewing or deploying. It builds
  the gallery with `./ziran`, checks the example tags against the pinned MUI
  inventory and versions local CSS/JS URLs by content hash. Include the generated
  `site/mui.html`, `site/mui/` and `site/assets/mui-runtime/` in the upload.
  These outputs are ignored by Git.
- `python3 scripts/site_links.py` verifies that every local href/src names a
  file in `site/` and every fragment names an id on its target page.
- `npm run format:check` covers changed JS/CSS.
- Browser verification: serve `site/` locally and capture phone and wide
  layouts in light and dark themes with a private headless Chromium.

Rebuild the documentation and check the complete site before pushing:

    python3 scripts/site_docs.py
    python3 scripts/site_assets.py
    node_modules/.bin/prettier --write site/*.html site/docs/*.html
    python3 scripts/site_links.py

For a temporary local preview, run `python3 -m http.server --bind 127.0.0.1
--directory site 8000` and open `http://127.0.0.1:8000/coverage.html`.
Use `/modules.html` for the inventory in this static preview. Stop the preview
when verification is complete. Cloudflare's worker redirects `/cockpit` to
`/coverage` and both `/coverage-modules` and `/cockpit-modules` to `/modules`,
preserving query strings and browser fragments. Retired catalog entries under
`/modules/` still return HTTP 410.

## Deployment

Deploy the verified `site/` directory with Wrangler using the existing
scoped Cloudflare credentials:

    npx wrangler@4.152.0 pages deploy site --project-name=ziran --branch=master --commit-hash=$(git rev-parse HEAD)

Then verify the production asset matches the deployed file, for example
`https://ziran-lang.org/assets/logo-capybara.png`.
