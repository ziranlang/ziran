# Optional vector rendering

`cairo_x11.c` paints the optional UI host's SVG geometry on an X11 window.
It registers through the host's drawing interface and owns no application state.
The checked native compiler includes it and `cairo-xlib` only when the compiled
program constructs an SVG element. Core execution and native apps without SVG
do not link Cairo. The full desktop UI runner includes the painter.

Android uses `SvgRenderer.java` and the small JNI adapter in
`src/platform/android/svg.c`. Browsers use SVG DOM elements. Geometry parsing,
clipping, ownership and native hit bounds belong to `src/ui/svg.c`; path parsing
and elliptical arc flattening live in `src/ui/svg_path.c`. Portable
chart calculations and series batching belong to `modules/charts/`. Separate
`M`/`L` contours share a drawing path without connecting different series.

The supported SVG subset is documented in `docs/typescript.md`. This module
does not claim a complete SVG implementation.
