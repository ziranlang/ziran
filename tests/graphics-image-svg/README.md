# Graphics SVG image consumer regression

Run from the SDK checkout:

```sh
python3 tests/graphics-image-svg/generate.py --check
python3 tests/graphics-image-svg/run.py --artifacts /tmp/graphics-image-svg
```

The generated fixture records the exact canonical `docs/ziran-architecture.svg`
bytes as authenticated record hex and an independently calculated SHA-256 digest.
Regenerate it with `generate.py` when that document changes.

The consumer calls the real `graphics/image` API with `image/svg+xml`. It checks
begin/append/finish, rejects a wrong digest, correctly hashed plain text and
non-SVG XML, then gives the valid handle to a visible image. A frame callback
requires `pollImage` to become ready after actual platform decoding. Merely
accepting the bytes at finish is insufficient.
The same consumer holds 128 small thumbnails, authenticates seven simultaneous original handles, verifies
that the eighth is rejected, cancels them and decodes a new image from a
released slot. Original README images share the existing bounded pool.

One portable ZX image runs on Linux in private Xvfb and in the web host. Pixel
checks require the architecture diagram's green box and white side nodes;
the browser checks the actual image canvas, not a replacement DOM SVG. Artifacts
stay outside the checkout. The runner needs Xvfb, xdotool, ImageMagick, Chromium
and the checkout's Playwright dependency. No installed application is changed.
