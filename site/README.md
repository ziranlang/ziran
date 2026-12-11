# Ziran website

Maintained sources for https://ziran-lang.org/. Deployed to the Cloudflare
Pages project `ziran` from this directory.

## Pages

- `index.html`, `get-started.html`, `examples.html`, `ui.html`: hand-written
  pages. Every command, code sample and printed output on them was verified
  with this checkout's `./ziran`.
- `cockpit.html`: CSS, TypeScript, HTML, Lua and C coverage statistics and diagrams,
  followed by source evidence and searchable feature matrices. Each suite keeps
  its own measurement time; embedded reports are saved local results.
  Update a suite's chart, cases, source hashes and searchable matrix together:

      python3 scripts/site_coverage.py capture css --output /tmp/ziran-css-inputs.json
      npm run coverage:css -- --output /tmp/ziran-css.json
      python3 scripts/site_coverage.py update --report /tmp/ziran-css.json --inputs /tmp/ziran-css-inputs.json
      npx prettier --write site/cockpit.html

  Use `c` and `coverage:c` for the C99 frontend. The updater rejects reports
  whose captured inputs changed during measurement, preserves the other suites,
  and records local modifications without linking them as committed source.
  Commit, push and deploy the refreshed page; pushing compiler changes alone
  does not update this saved snapshot.
- `cockpit-modules.html`: the separate module inventory, source hashes and
  implementation filters. Both Cockpit pages share `assets/cockpit.css`; their
  page scripts are `assets/cockpit.js` and `assets/cockpit-modules.js`.
- `docs.html` plus `docs/*.html`: rendered from the repository `docs/` by
  `python3 scripts/site_docs.py`. Relative links inside the docs point at
  their Gitea sources.
- `modules/`: hosts the Modules catalog app bundle from
  `apps/kryon/modules/build`, copied verbatim (flat `index.html`, scripts and
  `index.wasm`). It talks to the live Gitea APIs from the browser.

## Checks

- `python3 scripts/site_links.py` verifies that every local href/src names a
  file in `site/` and every fragment names an id on its target page.
- `npm run format:check` covers changed JS/CSS.
- Browser verification: serve `site/` locally and capture phone and wide
  layouts in light and dark themes with a private headless Chromium.

## Deployment

Deploy the verified `site/` directory with Wrangler using the existing
scoped Cloudflare credentials:

    npx wrangler@4.152.0 pages deploy site --project-name=ziran --branch=master --commit-hash=$(git rev-parse HEAD)

Then verify the production asset matches the deployed file, for example
`https://ziran-lang.org/assets/logo-capybara.png`.
