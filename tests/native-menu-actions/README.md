# Native menu actions

This fixture uses the generic `Popover` and the session-menu composition: a local
`item(title, run)` helper returns keyed buttons containing an SVG icon and a span,
a positioned flex-column popup, `onPointerEnter` hides runtime choices through a
signal update, and clicking dismisses the menu before invoking its closure.

Run from the SDK checkout (Xvfb, xdotool and ImageMagick required):

```sh
python3 tests/native-menu-actions/run.py --target zx --artifacts /var/tmp/menu-zx
python3 tests/native-menu-actions/run.py --target native --artifacts /var/tmp/menu-native
```

Both targets use the actual Linux renderer on a private Xvfb display. The runner
finds icon and label pixels in screenshots, moves the private pointer to them,
and clicks each of the three actions separately. It repeats with a pointer-enter
rerender, requires exactly the intended action receipt and checks dismissal
preceded that action. Screenshots, callback receipts, image hash and click
coordinates are saved outside the checkout. All child processes are terminated.

A passing fixture does not establish that the full Studio menu is fixed. This
minimal composition did not reproduce the reported Archive-to-New-task dispatch
in either the portable image or native executable; full-app event retention/geometry still needs separate
verification by its owner.
