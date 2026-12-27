# Kryon site

Static site for kryonlabs.com, deployed to the Cloudflare Pages project
`kryon` with `npx wrangler@4.152.0 pages deploy STAGING --project-name=kryon
--branch=master --commit-hash=SHA`.

- `index.html`: the live apps, the app list and the build steps.
- `live/`: browser builds of Explorer, Kanban, Workbook, Clock and the terminal view. `live.js`
  loads each one in a frame when its tab opens.
- `modules/`: overview and web build instructions for the package catalog.
- `assets/`: brand images and editorial fonts with their licenses.
- `design/`: sources that are not site content, such as the mascot recolor
  prompt and the sample files the live Explorer and Kanban start with.
  Wrangler `pages deploy` has no ignore list, so deploy from a staging copy
  that excludes `design/` and this README.

`_redirects` maps earlier `/apps/` links to each app’s canonical page.

## Live apps

Rebuild them from the Ziran root after an app or one of its modules changes.
Set `EMCC` to the Emscripten compiler.

```sh
ZIRAN_WEB_ASSETS="$PWD/site-kryon/design/explorer-sample" ./ziran build \
    ../../kryon/explorer/explorer.tsx --target web -o "$PWD/site-kryon/live/explorer/index"
ZIRAN_WEB_ASSETS="$PWD/site-kryon/design/kanban-sample" ./ziran build \
    ../../kryon/kanban/kanban.tsx --target web -o "$PWD/site-kryon/live/kanban/index"
sh ../../kryon/workbook/build-web.sh
./ziran build ../../kryon/clock/src/app.tsx --target web -o "$PWD/site-kryon/live/clock/index"
./ziran build examples/frameworks/xterm.tsx --target web -o "$PWD/site-kryon/live/terminal/index"
```

After any live app rebuild, run `node site-kryon/design/live.mjs` from the
Ziran root. It restores the loading bar, integrity and cache version for each
live build. It also regenerates the sitemap, titles, canonical URLs, social
metadata and structured data for all six apps, the homepage and build guide.
Keep the metadata markers in the three hand-written pages.

`node site-kryon/design/previews.mjs` renders the 1200 × 630 cards from
`design/preview.html` with headless Chromium. Set `CHROMIUM` for a nonstandard
binary path. Workbook uses its own illustration in `live/workbook/preview.jpg`.

Build against ZX01 packages. For a local SDK build, link each package in
`ziran.lock` to its source under `modules/` before running the commands above.
Explorer and Kanban need the current `mui` and `theme` sources for the browser
palette and iframe appearance. Kanban uses `process` and `kanban` for local files.

Workbook uses the web provider in `modules/gnumeric` and the Workbook C
calculation engine. Set `WORKBOOK_ENGINE_DIR` to its source directory when
it is outside the default build location in `../../kryon/workbook/build-web.sh`.
The live sheet saves in browser storage. Its File menu imports documents and
exports a Gnumeric file or a CSV of the first sheet.

## Checks

- `SITE_ORIGIN=https://kryonlabs.com python3 scripts/site_links.py site-kryon`
- `node site-kryon/design/check.mjs` checks each live image against the SDK's current ZX01
  format and each live page against its build. It then opens the homepage, guide and Modules at
  320, 390 and 1440 pixels and each live app at 390 and 1440 pixels in headless Chromium, with
  requests limited to this folder. On the homepage it opens every app tab. Set `CHROMIUM` for a
  nonstandard binary path.
