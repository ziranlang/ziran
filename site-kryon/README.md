# Kryon site

Static site for kryonlabs.com, deployed to the Cloudflare Pages project
`kryon` with `npx wrangler@4.152.0 pages deploy STAGING --project-name=kryon
--branch=master --commit-hash=SHA`.

- `index.html`: the live apps, the app list and the build steps.
- `live/`: browser builds of Explorer, Kanban and the terminal view. `live.js`
  loads each one in a frame when its tab opens.
- `assets/`: brand images, editorial fonts with licenses and the Workbook
  screenshot.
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
./ziran build examples/frameworks/xterm.tsx --target web -o "$PWD/site-kryon/live/terminal/index"
```

Kanban needs the browser provider of `ziran/process`. Until its lock includes
that version, link `modules/process` in `apps/kryon/kanban/ziran.local.toml`.
Workbook has no browser build: its spreadsheet engine is a native library.

## Checks

- `SITE_ORIGIN=https://kryonlabs.com python3 scripts/site_links.py site-kryon`
- Headless Chromium pass over both pages at 320, 390 and 1440 pixels, opening
  each live app.
