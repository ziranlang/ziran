# bench:core Chromium failure: native-module web resources

2026-12-18, claude-ziran-shovey-memory-fix-2 (coordinator queue item).

## Failure

`npm run bench:core -- --output …` measured all 9 Linux clients, then
`tests/benchmarks/core/browser.mjs` failed at line 54 for `math` with three
console errors "Failed to load resource: 404" (desktop result
`5d55c9c8fbd00a228c9f2765a50c2fddc72d`).

## Actual missing requests

Focused repro (scratch `/mnt/storage/Projects/tmp/bench-core-repro/repro.py`,
work dir kept at `/var/tmp/harmony/zx-core-math-xsxdt3c3`): math is the only
client whose image carries native providers (numpy), so its web build stages
`native-module.mjs` + `native-module.wasm`. `tools/web/publish.mjs` renames
them to `client-native-module.mjs` and `client.wasm`, and the generated page
references both. The browser.mjs server allow-list served only
`client(-web)?.(html|js|zx)`:

- `/math/client-native-module.mjs` — 404 (modulepreload, then dynamic import)
- `/math/client.wasm` — 404 (preload as=fetch)

## Fixes

1. `tests/benchmarks/core/browser.mjs`: serve the full artifact set a web
   build emits for one client stem (base trio, `client.wasm`,
   `client-native-module.mjs`, `client-guest.js`, `client-service-*.js|wasm`)
   with `.mjs`/`.wasm` MIME types and an exists-on-disk guard, so a referenced
   but missing file still fails strictly as a 404 console error.
2. `tools/web/build.ts`: the standalone web entry now passes a line-buffered
   `write` to the Runtime. The C (wasm) executor bridge delivers stdout as
   separate value and newline writes (native stdio merges them by buffering);
   unbuffered `console.log` per chunk split every print into "-74" + "\n"
   entries, which failed the output assert after the 404s were fixed.
   "line" writes append a newline, stream bytes carry their own, and a
   partial trailing line flushes when the program finishes.

## Verification

- Focused: rebuilt math web client, probe shows zero failed requests, zero
  console errors, all 16 values as single lines, output matches Linux;
  the real `browser.mjs … math` passes (Chromium 156.0.8078.114).
- Official fresh run under `flock /tmp/zx04-perf.aI5Mzl3l/bench.lock`,
  private Xvfb, `TMPDIR=B`, exit 0 (finished 03:27:10 UTC): "All 9 images
  matched in Chromium 156.0.8078.114." Output verified at
  `B/core-fixed.json`: 9 named clients, 9 samples per participant.
- Formatting: `npx prettier --check` clean on both files (format.py also
  reflowed one pre-existing nonconforming line in build.ts).

Error and parity checks unchanged and strict: `assert.deepEqual(errors, [])`,
per-client stdout equality, `client-web.zx == image_sha256`, module-graph,
revision-stability and uncommitted-module gates all still apply.
