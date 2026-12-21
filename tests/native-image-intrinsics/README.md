# Native image intrinsic dimensions

Run from the SDK checkout:

```sh
python3 tests/native-image-intrinsics/run.py --artifacts /var/tmp/native-image-intrinsics
```

The harness builds a portable ZX image against the current Graphics module,
launches the native renderer in a private Xvfb display, and asserts 33 real
`bounds()` receipts across three frames of source replacement. It checks:

- A 540px-wide SVG with automatic height.
- 100% PNG and 30% WebP widths resolved once against a 600px containing line.
- Natural packed image dimensions in inline and flex layout.
- Authored height, both authored dimensions, CSS aspect ratio and maximum width.
- Automatic dimensions following live source changes while authored dimensions
  remain fixed, without rebuilding the tree.

Sources are the existing `docs/ziran-architecture.svg` (540×280),
`examples/counter/social.png` (1200×630) and packed
`tests/markdown-document-view/images/mark.png` (48×48). `social.webp` is a lossless
WebP encoding of `examples/counter/social.png`, generated with:

```sh
convert examples/counter/social.png -define webp:lossless=true tests/native-image-intrinsics/social.webp
```

Raster sources stay binary in Git. The harness creates authenticated record
input in a temporary `assets.ts`, deterministically rewrites the `view.tsx`
template's relative imports to current checkout files, and deletes the scratch
consumer after the run. `results.json` records original source hashes, image and
runner hashes, launch configuration and measured boxes. `images.png` shows the
actual rendered images. App and display logs are separate.

For a negative baseline, supply a preserved renderer from before the fix and an
explicit provider configuration. A successful current run writes `launch.json`
with the exact provider paths, which can be reused while those files exist:

```sh
python3 tests/native-image-intrinsics/run.py \
  --host /var/tmp/intrinsic-images-baseline-host \
  --launch-config /var/tmp/native-image-intrinsics/launch.json \
  --baseline --artifacts /var/tmp/native-image-intrinsics-before
```

This invokes the supplied old runner directly with `--config` and verifies the
old SVG/PNG 60px heights and doubly applied 30% width (54px). It never launches the current runner for that baseline.
External commands have bounded timeouts; timed-out command groups are killed and
reaped. The app's exact process group and private display are cleaned up on all
assertion paths. No visible desktop, installed app, network fetch or deployment
is involved. Native AOT and browser rendering are outside this fixture's claim.
