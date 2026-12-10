# Kryon site

Static site for kryonlabs.com, deployed to the Cloudflare Pages project
`kryon` with `npx wrangler@4.152.0 pages deploy site-kryon --project-name=kryon
--branch=master --commit-hash=SHA`.

- `apps/`: one page per pinned application (Terminal, Explorer, Workbook).
- `assets/`: brand marks, the dragon mascot, editorial fonts with licenses and
  showcase screenshots.
- `design/`: local design notes (for example the mascot recolor prompt). This
  directory is documentation, not site content: wrangler `pages deploy` has no
  ignore list, so deploy from a staging copy that excludes `design/`.

## Checks

- `SITE_ORIGIN=https://kryonlabs.com python3 scripts/site_links.py site-kryon`
- Headless Chromium pass over every page at 390/1440 light and dark, stored
  under `~/.cache/ziran/site-verify-kryon/`.
