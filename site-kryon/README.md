# Kryon site

Static site for kryonlabs.com, deployed to the Cloudflare Pages project
`kryon` with `npx wrangler@4.152.0 pages deploy STAGING --project-name=kryon
--branch=master --commit-hash=SHA`.

- `index.html`: the live apps, the app list and the build steps.
- `live/`: browser builds of Explorer, Kanban, Workbook and the terminal view. `live.js`
  loads each one in a frame when its tab opens.
- `assets/`: brand images and editorial fonts with their licenses.
- `design/`: sources that are not site content, such as the mascot recolor
  prompt and the sample files the live Explorer and Kanban start with.
  Wrangler `pages deploy` has no ignore list, so deploy from a staging copy
  that excludes `design/` and this README.

`_redirects` sends the earlier `/apps/` pages to the app list.

## Live apps

Rebuild them from the Ziran root after an app or one of its modules changes.
Set `EMCC` to the Emscripten compiler.

```sh
ZIRAN_WEB_ASSETS="$PWD/site-kryon/design/explorer-sample" ./ziran build \
    apps/kryon/explorer/explorer.tsx --target web -o "$PWD/site-kryon/live/explorer/index"
ZIRAN_WEB_ASSETS="$PWD/site-kryon/design/kanban-sample" ./ziran build \
    apps/kryon/kanban/kanban.tsx --target web -o "$PWD/site-kryon/live/kanban/index"
sh apps/kryon/workbook/build-web.sh
./ziran build examples/frameworks/xterm.tsx --target web -o "$PWD/site-kryon/live/terminal/index"
```

After any live app rebuild, run `node site-kryon/design/live.mjs` from the
Ziran root. It restores the inline loading bar for Explorer, Kanban and
Workbook and updates each page's integrity and cache version from its build.
It also writes Workbook's page title, search description, canonical link,
social cards and WebApplication data. Keep the browser window title in
`apps/kryon/workbook/src/browser.tsx` aligned with `design/live.mjs`.
The shared image is `live/workbook/preview.jpg` (1200 × 630).

Use the current `modules/mui` and `modules/theme` links for Explorer and Kanban
until their package locks include the browser palette and iframe appearance
updates. Kanban also uses `modules/process` and `modules/kanban` for local files.

Workbook uses the web provider in `modules/gnumeric` and the Workbook C
calculation engine. Set `WORKBOOK_ENGINE_DIR` to its source directory when
it is outside the default build location in `apps/kryon/workbook/build-web.sh`.
The live sheet saves in browser storage. Its File menu imports documents and
exports a Gnumeric file or a CSV of the first sheet.

## Checks

- `SITE_ORIGIN=https://kryonlabs.com python3 scripts/site_links.py site-kryon`
- Headless Chromium pass over both pages at 320, 390 and 1440 pixels, opening
  each live app.
