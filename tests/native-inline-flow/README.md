# Native inline flow regression

Run from the SDK checkout:

```sh
python3 tests/native-inline-flow/run.py --artifacts /tmp/native-inline-flow
```

The authored TSX fixture mixes direct text, an inline block, a real checkbox,
a packed image and clickable links. It uses ordinary ZX elements and CSS,
without Markdown or HTML parsing. One portable image runs on a private Xvfb
display at 360px and 640px.

Pixel checks measure the actual colored objects and text, their relative order
and shared line, wrapping at both widths and the 40px text line height. Native
pointer events target the visible first link and the final wrapped link line;
their actual handlers must print distinct success receipts. Screenshots stay
outside the checkout. The runner needs Xvfb, xdotool and ImageMagick.
