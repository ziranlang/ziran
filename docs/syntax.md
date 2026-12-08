# App syntax — TSX-style modules with HTML elements

`.tsx` sources compile to `.zx` images via `tools/pack`; the C runtime
executes images only. Apps (bundles) and libraries share one `.zx`
extension; the header magic distinguishes them. Elements are intrinsic:
the packer emits a node tree with styles and the runtime performs layout
and painting.

## Core rules

- One `.tsx` file is one module.
- TSX/React syntax, typed with TypeScript.
- Lowercase tags are intrinsic elements; their behavior lives in the runtime.
- Capitalized names are components compiled from the same file.
- Local state is private (`useState`); handlers mutate it.
- Imports are ES-style; the root app owns the `window`.

## Module imports

```tsx
import Counter from "counter";     // premade app-kind widget (embed)
import { twice, gcd } from "math"; // premade library functions
import { useState, print } from "ziran";   // the built-in runtime module
```

Registry imports are extension-less. The compiler records a wildcard
import; the kind (app or library) is resolved from the manifest
(`ziran.toml`), the image header, or the registry file — never from the
name. A `.zx` source import records a wildcard import; the image header
distinguishes applications from libraries. `modules/` holds the premade imports; `math`
exports `twice`, `abs`, `sign`, `min`, `max`, `clamp`, `pow`, `gcd`,
`lcm`, `isqrt`, `div_ceil`, `lerp` and `half` (integer semantics).

The scene CLI builds dependency images before compiling calls. Library images
carry string parameter and result kinds, so incorrect argument kinds, arity or
missing exports produce compilation errors.

## Embedded text in scene sources

`@"relative/path.txt"` embeds UTF-8 text relative to the source file. A scene
module can use `@catalog` to embed resources supplied by its application's
manifest:

```toml
[modules.catalogs]
source = "catalogs.ts"
kind = "library"
files = ["i18n/en.txt", "i18n/de.txt"]
```

The single-line `files` array preserves order. Each file is prefixed with
`== INDEX` on its own line in the combined catalog. `@catalog` requires an
explicit resource injection; missing or unreadable files fail the build.
Resource paths and locale data belong to the application. The checked TypeScript
compiler uses ordinary text imports instead; see
[translation catalogs](../modules/i18n/README.md).

## Hello world

```tsx
// examples/hello.tsx
export default (
  <window title="hello" w={320} h={200} bg="#101010">
    <div padding={20}>
      <h1 color="#fff">hello world</h1>
    </div>
  </window>
);
```

## Counter

```tsx
// examples/counter.tsx
import { useState } from "ziran";

export interface CounterProps {
  start?: number;
  onChange?: (n: number) => void;
}

export function Counter({ start = 0, onChange }: CounterProps) {
  const [n, setN] = useState(start);
  const inc = () => {
    const next = n + 1;
    setN(next);
    onChange?.(next);
  };
  return (
    <div padding={16}>
      <p color="#fff" font-size={16}>count: {n}</p>
      <button onClick={inc}>+1</button>
    </div>
  );
}

export default (
  <window title="counter" w={220} h={140} bg="#101010">
    <Counter start={0} />
  </window>
);
```

## App metadata

Export one constant, `ziran`, to describe an application in a platform-neutral
way. It is read at pack time; values must be literal strings, numbers,
booleans, string lists or nested objects. Lists become indexed bundle keys
(`categories.0`), objects become dotted keys (`social.og.title`), and the packer
stores them in compact `META` records. `id` also becomes the bundle's
application identity. `icon` and `social.og.image` are source-relative paths to
PNG, JPEG or WebP files and are embedded as binary `ASSET` records.

```tsx
export const ziran = {
  id: "counter",
  name: "App",
  version: "0.1.0",
  description: "What the app does.",
  author: "Name <address@example.invalid>",
  categories: ["Utility"],
  lang: "en",
  dir: "ltr",
  themeColor: "#101010",
  icon: "icon.png",
  social: {
    og: { title: "App", image: "social.png" },
    twitter: { card: "summary_large_image" },
  },
};
```

The constant may carry a type annotation (for example `ZiranMetadata`, declared
in `types/ziran.d.ts`); the packer skips it like all other types.

There is no runtime metadata API: this is static packaging and publication data,
not mutable application state.

## Elements

The full tag set and defaults live in `src/elements.h`, shared by the packer
and runtime. It covers HTML document/semantic blocks, headings, text and inline
tags, links, lists, tables, form controls, and media.

- Inline tags keep source-order semantic children; native paint still uses the
  block's compact flattened text.
- `button` is an intrinsic box with `onClick`; links also accept `onClick`.
- `tr` lays its children horizontally; `td`/`th` are cells.
- `img`, `input`, `textarea`, `select`, media elements render as placeholder
  boxes; `input`/`textarea` show their `value` attribute.
- Non-rendering tags (`head`, `script`, `style`, `meta`, …) are skipped.

There is no `text` element; use block or inline HTML tags.

### Attributes

- `margin`, `padding`, `width`, `height`: numbers (single value, all sides)
- `bg`, `color`: `#rgb`, `#rrggbb`, or `rgb(r, g, b)` (integers or percentages)
- `font-size`: number
- `onClick`: handler name on `button`
- `className`: classes matched against CSS rules
- `style`: inline CSS declarations, applied after stylesheet rules

### Accessibility and semantics

The packer preserves meaningful element kinds and semantic attributes in the
bundle. Default roles follow tags: links, buttons, labels, images, inputs and
text areas, headings, lists, list items, tables, rows, cells, progress and
meter elements. An explicit `role` overrides the default.

Supported attributes include `id`, `href`, `for` (or `htmlFor`), `alt`,
`title`, `value`, `placeholder`, `name`, `type`, `role`, and standard ARIA
names/relationships/states: `aria-label`, `aria-labelledby`,
`aria-describedby`, `aria-details`, `aria-controls`, `aria-owns`,
`aria-activedescendant`, `aria-hidden`, `aria-live`, `aria-current`,
`aria-pressed`, `aria-orientation`, `aria-level`, `aria-valuetext`,
`aria-valuenow`, `aria-valuemin`, `aria-valuemax`, and the boolean states.
Existing short aliases such as `live` are accepted.

Boolean attributes may be literal values or expressions of state
(`aria-disabled={active}`, `aria-required={!ready}`); the accessibility tree
re-evaluates them after every handler. `label for="input-id"` names that
input, and `aria-labelledby` names an element from another element's content.

```tsx
<p id="status" aria-live="polite">saved {ready}</p>
<a href="#save" role="button" aria-disabled={!ready}
   aria-labelledby="status" onClick={save}>save</a>
```

## CSS

Side-effect CSS imports are embedded in checked ZX applications. The optional
native UI host computes styles from the current tree and interaction state;
the browser host supplies the embedded styles to its CSS engine. The static
scene packer instead computes its style table at build time. For the checked
frontend and its current limits, see [TypeScript](typescript.md).

```tsx
import "./css.css";
```

### Selectors

- Tag selectors (`p`, `button`), classes (`.card`), and ids (`#main`)
- Descendant combinators (`.card p`) and nested rules
- Specificity (ids, then classes, then tags) and source order decide conflicts
- Custom properties inherit from matching ancestor rules and resolve
  `var(--name)` when styles are computed
- The checked UI host supports `:hover`, `:active`, `:focus`, `:focus-visible`,
  `:enabled`, `:disabled` and `:checked`

### Properties

- `display`: `block`, `flex`, or `none`
- `flex-direction`: `row` or `column`; `justify-content`, `align-items`,
  `gap`, fractional `flex-grow` / `flex-shrink`, and the `flex` shorthand
- `margin`, `padding`: box shorthand (1-4 values) or per-side
  (`margin-top`, `padding-left`, ...); margins can be negative
- `width`, `height`: `px` or `%`
- `min-width`, `max-width`: `px` or `%` in the checked UI host
- `background` / `background-color`, `color`: `#rgb`, `#rrggbb`,
  `rgb(r, g, b)`, or `none`/`transparent` for background
- `font-size`: `px` or `rem`; numeric `font-weight`, `line-height`,
  `letter-spacing` and left/center/right `text-align`
- `min-height`, `max-height`: pixel/rem lengths
- `box-shadow`: up to three outer layers, with blur, spread and alpha colors
- `@media`: min/max viewport width and height in CSS pixels
- `border`: width and color; also `border-width`, `border-color`,
  `border-radius`
- `box-sizing`: `border-box`
- Checked UI host: `cursor`, solid `outline` and `outline-offset`
- Dialog `::backdrop` selectors: solid or transparent background; other native
  backdrop painting properties remain unsupported

Unknown or invalid declarations are ignored. The native engine implements a
subset of each property; the [coverage suite](../tests/coverage/README.md)
records measured behavior. The optional [Material theme](../modules/mui/README.md)
uses this shared engine without adding theme dependencies to core execution.

```css
/* examples/css.css */
:root { --accent: #6ea8fe; }
.card button {
  padding: 6px 12px;
  background: #28303d;
  border: 1px solid #4a5568;
  border-radius: 6px;
}
.title { font-size: 18px; color: var(--accent); }
```

## Script modules

A source without a `<window>` is a script. It must export `main` — as
`export default function main() { ... }`, `export default main`, or
`export function main()`. The packer compiles the body into the bundle's
entry handler (event 255); the runtime, seeing no WINDOW record, runs it
once headless and exits. Nothing opens a display.

Script bodies use the same statement subset as handlers: `const` locals,
`useState` slots and their setters, increments, assignments (`x = expr;`),
`if` / `else`, the full integer operator set
(`+ - * / % < > <= >= == != && || ! -`), `today()` — days since the epoch —
and `print(...)`, which writes one line to stdout, interpolating state values
for non-string arguments. Bundles stay tiny: `examples/sum.ts` packs to
53 bytes.

    build/pack examples/sum.ts -o build/sum.zx
    build/app-x11 build/sum.zx

`run.sh` auto-detects: choosing a script example in the menu runs it
headless.

## Handler language

Handlers, scripts, and `when` attributes share one statement subset:

- `const name = expr;` locals — folded at pack time into their use sites
  (a `const` is a substitution, not a runtime slot; use `let` for loop temps)
- `let name = expr;` mutable frame locals — per-call runtime slots,
  assignable like state; library exports use them for computation
- `while (cond) { ... }` loops (also inside library exports)
- assignment `state = expr;` and increments `state++` / `state--`
- `const arr = useStateArray(n);` reserves n contiguous slots; `arr[i]`
  reads and assigns share them (`d[i] = 1;`, `when={d[i]}`)
- `if (cond) ... else ...` with braces or a single statement
- `print(...)`: strings are literal text; numbers append as `%d` slots
- expressions: `+ - * / %`, comparisons `< > <= >= == !=`, logic
  `&& || !`, unary minus, and `today()` (days since 1970-01-01, UTC)
- handler parameters: `const toggle = (i) => { ... };` — the runtime
  supplies the value via the button's click argument

Division or modulo by zero aborts the handler with an error.

## Conditional rendering

Any element accepts `when={expr}`. The packer compiles the expression to
bytecode stored with the element; the runtime evaluates it against current
state before each layout pass and skips the element and its subtree while it
is zero. This drives state-dependent visuals without rebuilding trees:

```tsx
<button when={done} className="cell on" onClick={toggle}>x</button>
<button when={!done} className="cell off" onClick={toggle}>-</button>
```

`onClick` accepts a handler name or a handler call with one constant
argument: `onClick={toggle(i)}`. The argument is stored per button and
pushed as the handler's parameter at click time, so one parameterized
handler can serve many buttons (a whole row of day cells).

## Persistence

For bundle files, the runtime mirrors state to `<bundle>.state` after any
handler that changes it (atomic write via a temp file) and loads it back at
startup when the slot count matches. Deleting the `.state` file resets the
app. Memory bundles and headless scripts do not persist.

## Layout

Default flow is block: children stack vertically in the parent's content box.
A node with `display: flex` lays its children along `flex-direction` (row or
column), spacing them with `gap`, distributing free space per `flex-grow`, and
aligning with `justify-content` / `align-items`. Margins and padding are
applied; width/height are explicit (`px`, `%`) or auto; text wraps on spaces
to the content width. Buttons size themselves from their label. Borders and
corner radii are painted as declared. No grid, images, editable inputs, table
spans, or scrolling yet.

## Type system

TypeScript interfaces describe module props; types are skipped by the current
packer, not checked. Editor checking comes from `tsconfig.json` and
`types/ziran.d.ts`.

## Tooling

Apps are real `.tsx` files. VS Code type-checks them using `tsconfig.json` and
`types/ziran.d.ts`, which declares the module (`useState`, `print`), side-effect
`*.css` imports, and accepts intrinsic tags/attributes.
