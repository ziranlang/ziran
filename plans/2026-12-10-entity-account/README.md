# Entity account proposal source

`index.html` is the review document. `mockup.html` and its companion files render
proposed screens using illustrative profile details. The static renderer uses no
account services or secret values.

From the Ziran root, build and verify the self-contained review copy with Node
22+, Chromium, private Xvfb and Python 3 with Pillow. The script copies the
handwritten sources, extracts the current Entity artwork from its atlas and
writes the four sets of PNGs. It checks the rendered links, layout and images.
An optional path argument selects the delivery folder.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS HARMONY_DESKTOP_RECOVERY=0 xvfb-run -a node plans/2026-12-10-entity-account/render.mjs
```

The default delivery folder is `/home/wao/Pictures/Entity account proposal/2026-12-10`.
Open its `index.html` locally to review. The dated source directory can be
reviewed in text form and the browser version is complete after rendering.
