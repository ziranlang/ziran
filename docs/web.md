# tao2web

`tao2web` is a standalone `.tao` bundle converter. It emits an HTML document,
compiled styles and, when needed, a small JavaScript host for Tao's existing
handler bytecode. It does not parse TSX or require a JavaScript framework,
package manager, browser-side binary loader or native painter.

```sh
make tao2web bundle
build/tao2web build/counter.tao -o build/web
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

Static bundles produce only HTML and CSS. Output filenames are fixed;
conversion overwrites those generated files in the chosen directory. It
does not remove unrelated or stale files already there.

The runtime implements Tao's integer state, handler arguments, indexed state,
arithmetic/comparisons, branching, `today()` and `print()` (to the browser
console). State starts from the bundle defaults and lives in browser memory;
native `.state` files, persistence and hot reload are not imported.

## Modules

- `src/bundle_read.c` and `src/bundle_bytes.h`: the same decoder used by native
  hosts and the converter. There is no separate web bundle parser.
- `src/vm.c`: evaluates initial conditions during conversion.
- `tools/tao2web/main.c`: command, HTML/CSS output and client binding data.
- `tools/tao2web/runtime.js`: DOM event/state host, embedded in the executable
  at build time with `xxd`. Conversion needs only the executable and bundle.

`data-tao`, `data-tao-style` and `tao:text:` comments belong to the converter.

## Current format limits and open integration

The existing v1 packer flattens inline tags and omits semantic attributes and
document metadata. A converter cannot reconstruct information missing from
its input. Preservation of links, labels, mixed content, accessibility
attributes and document metadata is pending a shared-format update;
the converter must be adapted to that agreed model before claiming complete
semantic HTML export.

This version exports one window as one page. Headless script bundles, nested
`html`/`body` wrappers and dynamic input/textarea values are rejected explicitly.
Images and links currently lack their source attributes in v1 bundles.
There is no router, request-time renderer, asset copier or automatic sitemap.
