# Pending Markdown images

This regression uses shared `MarkdownView`, one constant Markdown source and the
existing packed PNG from `markdown-document-view/images/mark.png`. Its resolver
returns `undefined` for `first.png` and `null` for `second.png` until separate
signals become ready. The source destinations are never replaced with another
URL. Real buttons resolve each destination independently and reset both.

Run builds sequentially from the SDK checkout:

```sh
python3 tests/markdown-pending-image/run.py --target zx --artifacts /var/tmp/pending-zx
python3 tests/markdown-pending-image/run.py --target native --artifacts /var/tmp/pending-native
python3 tests/markdown-pending-image/browser.py --artifacts /var/tmp/pending-web
```

Native checks use private Xvfb with the actual renderer and real pointer clicks.
They require the process to remain alive, three red prose lines to remain
painted, and zero, one or two distinct bands of the real PNG's green pixels.
Six screenshots cover pending, undefined ready, both ready, reset, null ready
and both ready in reverse order. Callback receipts, image hashes and measured
pixel bands are saved outside the checkout. Xvfb and the application are stopped
on success and failure. Requires Xvfb, xdotool and ImageMagick.

The browser runner builds the same source to ZX and packages that image for web;
it uses headless Chromium through Playwright. It checks absent pending image
nodes, exact resolved alt labels, loaded PNG dimensions, retained prose and no
page errors in the same six states. The temporary local HTTP server is stopped
after the check. No installed app or visible desktop is accessed.

The parent owns the shared nullish-source fix in `modules/ui/markdown-view.c`
and its API documentation. These fixtures contain no module/runtime changes.

Verification: the pre-fix UI module at
`da541d74f31adb3c67593f6bca4f2bf75c31196f` was tested from an isolated scratch
copy of `markdown-view.c` with only dependency paths rewritten. It fails before
mapping a window with `TypeError: property access requires an object`. The fixed
shared implementation passes all six stages in the native ZX renderer and web.
The first native executable build exceeded the original 180-second harness limit;
the runner now permits 600 seconds and kills/reaps its whole command process group
on timeout. Native executable verification must be reported separately.
