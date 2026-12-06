# zi2web

`zi2web` is a standalone `.zx` bundle converter. It emits an HTML document,
compiled styles and, when needed, a small JavaScript host for Ziran's existing
handler bytecode. It does not parse TSX or require a JavaScript framework,
package manager, browser-side binary loader or native painter.

```sh
make zi2web bundle
build/zi2web build/counter.zx -o build/web
```

Serve the output directory with an HTTP server. Interactive pages use ES
modules, so opening the HTML through a `file:` URL is not supported.

## Output

- `index.html`: the initial content, with state slots substituted and `when`
  conditions evaluated during conversion. Content exists before JavaScript
  runs. Hidden conditional branches remain in the document for later updates.
- `style.css`: the bundle's deduplicated computed styles, mapped to browser
  CSS. The browser performs layout. Window title and background are retained;
  window dimensions do not constrain the browser viewport.
- `app.js` and `runtime.js`: emitted only for interactive bundles. These
  attach handlers to existing elements and update bound text nodes and
  visibility without rebuilding the document.
- Embedded icon and social images are written as real binary files rather than
  inlining base64 data in HTML. Metadata supplies the document language and
  direction, title, description, author, application name, theme color, color
  scheme, canonical URL and social tags. An icon with identity and name also
  emits `manifest.webmanifest`.

Static bundles produce only HTML and CSS plus embedded image files. Output filenames are fixed;
conversion overwrites those generated files in the chosen directory. It
does not remove unrelated or stale files already there.

The runtime implements Ziran's integer state, handler arguments, indexed state,
arithmetic/comparisons, branching, `today()` and `print()` (to the browser
console). State starts from the bundle defaults and lives in browser memory;
native `.state` files, persistence and hot reload are not imported.

## Modules

- `src/bundle_read.c` and `src/bundle_bytes.h`: the same decoder used by native
  hosts and the converter. There is no separate web bundle parser.
- `src/vm.c`: evaluates initial conditions during conversion.
- `tools/zi2web/main.c`: command, HTML/CSS output and client binding data.
- `tools/zi2web/runtime.js`: DOM event/state host, embedded in the executable
  at build time with `xxd`. Conversion needs only the executable and bundle.

`data-ziran`, `data-ziran-style` and `ziran:text:` comments belong to the converter.

## Semantics and limits

The shared v3 format retains application metadata, assets, element tags, semantic attributes and ordered
text children. Conversion preserves inline markup and source order without
repeating the native painter's flattened text. Links, label relationships,
roles, language, form metadata and ARIA attributes become HTML attributes.
Dynamic boolean and numeric attributes are evaluated for the initial HTML
and refreshed after handlers run. Native boolean attributes use presence;
ARIA booleans use explicit `"true"` and `"false"` values.

This version exports one window as one page. Headless script bundles, nested
`html`/`body` wrappers and dynamic input/textarea values are rejected explicitly.
There is no router, request-time renderer or
automatic sitemap. Only information actually recorded in the input bundle
can be exported; the converter does not recover discarded source attributes.
