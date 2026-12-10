# Ziran website

Maintained sources for https://ziran-lang.org/. Deployed to the Cloudflare
Pages project `ziran` from this directory.

## Pages

- `index.html`, `get-started.html`, `examples.html`, `ui.html`: hand-written
  pages. Every command, code sample and printed output on them was verified
  with this checkout's `./ziran`.
- `docs.html` plus `docs/*.html`: rendered from the repository `docs/` by
  `python3 scripts/site_docs.py`. Relative links inside the docs point at
  their Gitea sources.
- `modules/`: hosts the Modules catalog app bundle at `/modules`. Until that
  bundle is integrated, a small landing page links to the Gitea organization.
  It carries no catalog data and is replaced wholesale on integration.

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
