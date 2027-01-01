# Checked TypeScript sources

Ziran checks TypeScript and TSX, then links the modules into ZX.
[Native builds](architecture.md#native-compilation) compile ZX through LLVM and Clang.
Browser packaging and editor checks use Node 22.18+ and `npm ci`.
The pinned TypeScript checker supplies the editor and reference diagnostics.

```sh
./ziran check examples/greetings/main.ts
./ziran run examples/greetings/main.ts
./ziran build examples/greetings/functions.ts -o build/functions.zx
./ziran build build/functions.zx --target native -o build/functions
./ziran build examples/two-counters/main.tsx --target native -o build/counters
./ziran build examples/two-counters/main.tsx --target web -o build/counters-web
```

Words after the source in `ziran run` are passed to the program as its
arguments (`process.argv` in the [process module](../modules/process/README.md)).
Put `--` first when the first argument starts with a dash.

Serve web output over HTTP. Its runtime needs a browser, not Node or npm.
Building a library as a native executable initializes it and exits; exports
are available for reuse through the ZX image and the C embedding API.
Because the entry file's exports can be called from outside with anything, an
untyped JavaScript parameter of an exported function or component there takes
the rules for every kind of value. One that only the program itself calls,
also an export of a file it imports, holds what its calls give it, unless the
program has C or Lua modules, which could call it too.

## Temporal dates and times

`Temporal` is available without a document or window. A program that uses it
contains the C module `ziran/javascript/temporal`, so it gives the same results
in the ZX runner, in native programs and in a browser.

```ts
const date = Temporal.PlainDate.from("2024-02-29");
const start = new Temporal.Instant(0n).toZonedDateTimeISO("+01:30");
const elapsed = Temporal.Duration.from("PT1H30M");
// date.dayOfYear is 60, start.minute is 30, elapsed.total("minutes") is 90.
```

The shared subset includes ISO date and time fields, comparisons, duration
strings and totals, nanosecond instants, and rounding in UTC or fixed offsets.
`Date.toTemporalInstant()` and `Temporal.Now.instant()` produce the same
instant type. Native support is partial. Named regional time zones, non-ISO
calendars and the full set of arithmetic and formatting options are outside
this subset. Type declarations cover more operations than the runtime.

## Supported source constructs

- Static relative TypeScript/TSX imports and `.zx` imports. A `.zx` import is
  typed by the `.zx.d.ts` file that the build writes beside the image; the image
  carries no source-language types. Named exports and default values. Dependency initialization is
  ordered; cyclic initialization and external package runtimes are rejected.
- Source `import type` bindings are checked without initializing or emitting the
  type-only dependency. Cycles between source type declarations are allowed.
  `export type {Name}` and `export type {Name as Alias} from "./module"` expose
  types to importers without introducing local names or binding host services.
- `const`, `let`, `var`, typed parameters, return types, interfaces, aliases and
  destructured parameters/bindings. Types are checked before code generation.
  Optional properties accept explicit `undefined` under the checker's strict
  non-exact-optional rules, while other supplied values retain their field type.
- An interface can extend `Uint8Array` or another array type with further
  methods, as Node's `Buffer` does. Values keep their element access and
  built-in methods, and the declared methods are properties that the module
  creating the value supplies. Overloaded call signatures and repeated method
  declarations are selected by argument count and type.
- `var` binds in the enclosing function or module. The binding starts as
  `undefined`. Initializers run in source order and repeating `var x` leaves
  the current value intact. Closures created in a `for (var i …)` loop share
  one `i`. Use `let` for a separate binding on each iteration.
- Indexed property types such as `Records["habits"][number]`, optional fields,
  unions of literal property names, and numeric tuple indices. The checker also
  handles generic calls and aliases, mapped types, conditional types and
  template literal types within the supported subset.
- Functions, closures, recursion, default and optional parameters, local
  mutation, `if`, conditional expressions, `while`, and `for` loops with
  labelled or unlabelled `break` and `continue`.
- Classes with fields, accessors, static blocks and inherited constructors.
  Functions support explicit receivers, `arguments`, `call`, `apply` and `bind`.
- Synchronous and asynchronous generators with `yield`, `next`, `return` and
  `throw`. Each iterator retains its own local variables between calls.
- `DisposableStack` and `AsyncDisposableStack` run registered cleanup actions
  in reverse order. Multiple cleanup failures use `SuppressedError`.
- Type predicates preserve known object fields, including a following broader
  object guard. Array checks retain known element types and exclude array
  branches when false. Compound guards join their possible types; narrowed const
  initializers remain available in declared closures. Flow analysis is partial.
- Numbers, booleans, strings, null, undefined, arrays and record objects.
  Arithmetic uses doubles, including fractional division, NaN and infinities.
  Strict equality, comparisons, short-circuit and nullish operators work.
  Bitwise operators use JavaScript's signed/unsigned 32-bit conversions.
- String templates, indexing, `length`, `charAt`, `charCodeAt`, `slice`,
  `indexOf`, `includes` and primitive `toString`. Tagged templates receive
  a frozen `TemplateStringsArray` with a `raw` property. `String.raw` keeps
  escape sequences intact while substituting expressions.
- Array indexing, `length`, `push`, `map`, and record field reads and writes.
  In `[1, , 3]` the length is three, `1 in array` is false and `map` skips
  the empty slot. An explicit `undefined` occupies its slot. Array unions
  and conditional arrays preserve the item type in map callbacks, indexing and
  destructuring. Push checks each possible array branch.
- `Number` for primitive values: decimal/exponent and unsigned binary/octal/hex
  strings, Unicode whitespace, signed zero, NaN and infinity. Numeric separators
  and invalid string grammar yield NaN. Object-to-primitive conversion is not
  implemented.
- `String`, `String.fromCharCode`, `typeof`, `Array.isArray`, `Object.keys`
  for record objects, `Date.now`,
  `Math.floor/ceil/trunc/round/abs/sign/sqrt/cbrt/min/max/hypot`,
  `Math.sin/cos/tan/asin/acos/atan/atan2`, `Math.pow/exp/log/log2/log10` and the
  `Math.PI/E/LN2/LN10/LOG2E/LOG10E/SQRT1_2/SQRT2` constants.
- `JSON.parse` and `JSON.stringify` for JSON values without revivers/replacers.
  `parseJson` from `ziran` returns `{ok,value,error}` for untrusted input without
  throwing. Serialization rejects cycles; parsing preserves Unicode escapes,
  embedded NULs and unknown object fields. Parsed objects have own fields only.
- `print`, `today`, `signal` from `ziran`.
- Side-effect `.css` imports and default `.txt` imports. Use `.txt?resource` to
  embed the original UTF-8 bytes as a `text/plain` resource. PNG, WebP and AVIF
  imports are image resources; Opus and WAV imports are sound resources for the
  [audio module](../modules/audio/README.md). Default `.bin` imports carry
  opaque binary resources with MIME type `application/octet-stream`. Resource
  contents are embedded in the module image; deployed apps do not read source files.
  Reusable translation lookup is in [modules/i18n](../modules/i18n/README.md).
- `readData(namespace, key, initial)` and `writeData(namespace, key, value)`
  from `ziran`, for strings and signed 32-bit integers.
- Optional `modules/storage/documents` supplies namespaced UTF-8 document reads,
  atomic native writes and removal through an explicit service provider. It is
  excluded from applications that do not import it; see
  [document storage](../modules/storage/README.md).
- `localTime(epochSeconds)` for local calendar fields and offset minutes;
  `randomId()` for 128 random bits as hexadecimal, supplied by the system host.
  The 32-bit native time host currently rejects timestamps outside 1901–2038.
- Function components, intrinsic TSX nodes, conditional/dynamic child values,
  CSS classes, inline styles, `onClick`, `onContextMenu`, `onKeyDown`, `onWheel`, pointer down/move/up/cancel
  handlers and single-string `onInput` handlers. Single-select controls also
  support `onChange(value)`. The element pressed keeps the pointer: its move,
  up and cancel handlers receive the drag until release. Give a dragged element
  an `id` when the drag changes the tree's shape before it, since an element
  without one is followed by its place in the tree.

Components are ordinary function calls that construct nodes. Dynamic child
expressions, including `array.map`, run again during an update. Keep persistent
interaction state outside those expressions and pass it into shared components;
there is no implicit component-instance or hook storage.

`onClick(event)` handlers on native block containers, images, buttons and inputs
receive clicks in descendant-to-ancestor order, matching the browser host.
Returning true consumes the click and prevents its default action, as with
keyboard and wheel handlers. False or void allows propagation. A container's
click surface sits behind its child controls and does not add a tab stop.
Native inline spans do not yet have independent click surfaces.

`onContextMenu(event)` follows the same order and hit surfaces for a secondary
click. The Linux and Android (API 23 and later) hosts send it when the right
mouse button is pressed, with `button` 2 and `pointerType` `"mouse"`. It closes
open selects and popovers like a primary press, skips disabled targets and leaves
focus and captured primary drags unchanged. On Android a long press with a finger
sends it too, with `button` 0 and `pointerType` `"touch"`. A handler that returns
true cancels the press; otherwise the press can select text. Browsers deliver their `contextmenu`
event, which can also come from touch long-press or the keyboard. Check `button`
and `pointerType` when only a pointer's secondary button should act. Returning
true consumes the event and suppresses the browser menu.

The native UI host supports rectangular `overflow:clip` on boxes, with nested
clip intersections for descendant scene paint and pointer hit testing. Clipped
overflow does not enlarge document scrolling. `visible` is the default;
`inherit`, `initial` and `unset` are supported for this property. This follows
the non-scrollable clipping model in [CSS Overflow 3](https://drafts.csswg.org/css-overflow-3/#valdef-overflow-clip).
Active text editors and focus outlines retain ancestor clipping; dialogs,
popovers and native select popups escape ancestor clips in their top layer.
Axis-specific overflow, clip margins, rounded overflow clips and scroll
containers are not implemented yet.

`onWheel(event)` receives viewport coordinates, `deltaX`, `deltaY`, `deltaZ`,
`deltaMode` and Shift/Control/Alt flags. Returning true consumes the event;
false or void allows it to bubble and then scroll normally. Native wheel input
currently supplies vertical pixel deltas (`deltaMode=0`), with horizontal and
Z deltas zero. Controlled modals limit wheel handlers to their active subtree.
Wheel dispatch belongs to the optional UI host and adds no ZX instruction.

Ziran supports async functions, `await`, optional chaining, array, object and
call spreads, and `try`/`catch`/`finally` with `throw`. Async calls schedule a
task and return a promise. Awaiting a pending promise suspends the task until
it settles. The browser can run an async `main`, and event updates render as
async tasks progress. The browser TypeScript executor supports these
tasks. The browser C executor used for Lua bindings still rejects async code.

Standalone programs can use `eval` and `Function` with literal source strings.
The source of `Function` or an indirect `eval` can also join strings, variables with a
string as their first value, and parameters that callers of the function give a string.
The compiler parses those strings when it builds the program. It cannot compile
source assembled at runtime. In sloppy JavaScript a direct `eval` declares its
variables and functions in the function that calls it, and a function declared in
a block is also a variable of its function. It can also use `with`, except
that `eval` and `Function` always mean the global functions there. Assigning an
undeclared name adds it to the global object. Sloppy code from `eval` or `Function` also goes on when an object refuses a write or a `delete`. Other limits include delegation through `yield*`,
destructured generator locals and some implicit type conversions.
Declarations alone do not supply runtime implementations.

The [coverage report](https://ziran.run/coverage/typescript) measures a pinned
set of syntax, library, execution and diagnostic cases. A passing case establishes
only the behavior exercised by that program. For a local measurement, run
`npm run coverage:typescript -- --require-complete`.

Native text editing supports Unicode typing, caret movement, selection, word
deletion, undo/redo, clipboard transfers and length limits. Desktop textareas
wrap words and long words, preserve explicit line breaks, select across lines,
move vertically while retaining the horizontal position, and scroll the caret
into view. Home/End move within a visual line; Ctrl+Home/End move through the
whole value. Clicking or dragging uses both coordinates. Field text follows
the configured padding on desktop and Android.
The browser preserves input elements through redraws and IME composition;
Android uses system EditText controls. Native documents scroll with the mouse
wheel/Page Up/Page Down on desktop and by dragging on Android; focus is revealed
when typing or changing the viewport. The desktop editor and X11 clipboard are
separate modules in `src/ui/` and `src/platform/x11/`.
Single-select fields support options, labelled/disabled option groups, controlled
values, initial `selected` options and persistent uncontrolled selections.
Desktop and Android share the optional `src/ui/select.c` popup module. It handles
scrolling, disabled choices, keyboard navigation, type-ahead and accessible
combobox/option roles. Escape, outside clicks and Android Back dismiss the popup.
The browser uses HTML select elements; both selection callbacks receive the
option value as a string, with `onInput` before `onChange` for a changed choice.
A select with `multiple` or a `size` above 1 is a list box with that many rows, or
four. Its options are boxes that CSS can style, also with `:checked`. A click
chooses one option; with `multiple`, Ctrl adds or removes one, Shift chooses a
range, and a tap adds or removes. Arrow keys, Home, End, Page Up, Page Down,
type-ahead, Ctrl with arrows and Space, and Ctrl+A work as in browsers. With
`multiple`, the callbacks receive the list of chosen values, and `value` takes one.
Dragging over options does not choose a range yet. This is not yet the full HTML
form API: specialized pickers, constraint validation and additional form events
remain to be implemented.
The optional image host decodes PNG and WebP resources; the
[avif module](../modules/avif/README.md) adds AVIF;
audio and video hosts remain unimplemented.
The optional [mui theme](../modules/mui/README.md) supplies light/dark palettes,
thirteen configurable type variants, spacing, density, shapes, control states,
navigation surfaces and 25 elevations. Its separately imported `theme` and
`colors` helpers also run headlessly. Checkbox/radio `onInput` and `onChange`
callbacks receive booleans. Controlled `checked` and uncontrolled `defaultChecked`
inputs support label activation, Space and named radio arrow navigation. The
optional `mui/switch` component uses the existing button input/focus behavior.
Range inputs support controlled `value` and uncontrolled `defaultValue`, finite
decimal bounds and steps, continuous `step="any"`, pointer capture, arrow keys,
Home/End, Page Up/Down and associated labels. `onInput` reports live numeric
strings and `onChange` reports commits. The optional `mui/slider` component uses
that shared control; its `onChange` and `onCommit` callbacks expose those two
stages. Android exposes range accessibility information and adjustment actions.
The native CSS engine is separated into
stylesheets, selectors and values under `src/ui/css`. It supports hover, active,
focus, focus-visible, focus-within, enabled, disabled and checked states,
attribute selectors, scoped custom
properties, width constraints, fractional flex factors, cursors and focus
outlines, line height, letter spacing, text alignment, numeric font weights,
box shadows of up to three layers, outside or `inset`, and viewport width/height media queries. These are
partial CSS implementations; the opt-in coverage suite
records missing behavior separately.

`style` takes CSS text or an object as in React, for example
`style={{ marginTop: 8, flexGrow: 1, "--ink": "#0a7" }}`: names in camel case, and
numbers are pixels unless the property has no unit.

Native text blocks also support inherited `white-space: nowrap` and
`text-overflow: clip | ellipsis`. No-wrap text collapses ASCII spaces and line
breaks and retains inline font/color runs; ellipsis requires horizontal overflow
clipping and leaves the full node value available to accessibility. Custom
overflow strings, two-sided overflow markers and bidirectional text overflow
remain unimplemented.

`line-clamp: 3` shows the first three lines of an element's own text, with an
ellipsis at the end of the last one unless `no-ellipsis` follows the number. It
also works as `-webkit-line-clamp` together with `display: -webkit-box` and
`-webkit-box-orient: vertical`, as in browsers. Lines in blocks inside the
element aren't counted.

Lines end where Chromium ends them: after spaces and hyphens, and between
Chinese, Japanese and Korean characters. A word that is too long for its line
stays whole and sticks out, and flex rows and grids make room for it unless the
item has `min-width: 0`. `overflow-wrap: break-word | anywhere` splits such a
word; `word-break: break-all | keep-all` and `white-space: pre | pre-wrap |
pre-line` work too. React Native's `Text` always splits a word that is too long,
as on Android. Thai, Lao, Khmer and Burmese end lines between any two letters,
since Ziran has no dictionary for them.

Use `array.map` for repeated children. Do not use the scene compiler's custom
`each` element or app-specific hooks in checked sources.

The optional native data host uses SQLite in `$XDG_DATA_HOME/ziran/<namespace>`
or `$HOME/.local/share/ziran/<namespace>`, keeping the existing `main` instance
and keys. The browser uses local storage. Embedded hosts supply `read_data` and
`write_data` callbacks; a missing data host fails explicitly. Core execution
does not link SQLite or the UI.

The two-counter folder retains `host.tsx`/`ziran.toml` for the existing packaged
scene example; `main.tsx` and `counter.tsx` exercise the checked module compiler.

On X11, pass a PNG image handle to `windowIcon` on `<window>` to change the
task switcher icon. Use images up to 1024 pixels per side and 4 MiB encoded.
Omit the handle to restore the packaged icon.

`viewport()` from `ziran` returns logical `width` and `height` and the flags
`maximized`, `fullscreen` and `focused`. X11 reports all three after the desktop
changes the window, and Windows reports `maximized`. Other hosts return false.
A focus change runs frame handlers but does not refresh the view. Native windows reflow on resize. Android uses density-independent
coordinates and reflows when the keyboard changes the available height. The
optional UI host supplies this capability; calling it without that host fails.
`bounds(id)` from the same module returns an element's `{x,y,width,height}` in
viewport coordinates, or `undefined` when it is absent. The result also has
`offsetX` and `offsetY` from the inside of the parent's border, the four border
widths `borderTop` to `borderLeft`, and `scrollX`, `scrollY`, `scrollWidth` and
`scrollHeight`. In a frame callback, `scrollEdgeActive` tells whether this
box still shows an overscroll glow or stretch, even after its offset stops.
It does not subscribe the view to animation ticks. On the first render a
new element has no bounds yet. Bindings that measure an element are evaluated
again after layout settles; changing its own size based on its bounds must
converge. The hosts reject a layout that still changes after eight passes.
Every host, the browser included, measures the completed layout in
`src/ui/bounds.c`, so expressions never read a partially updated dialog or
popover, and refreshes measured bindings when scrolling. While a program starts,
its view is not open yet: `viewport()` already answers, `bounds()` and `focus()`
fail.

For a stable, uniquely identified sizing element, `data-ziran-measure="retain"`
lets the native renderer start with its previous rectangle when the element
mounts again. Place the element before any binding that measures it. An absent
ID still returns `undefined`. The renderer compares the estimate with the new
layout before painting and reruns bindings if the size or position changed.
Use this only for geometry that converges from either an estimate or an empty
measurement. Cached rectangles are bounded and can be discarded at any time.

For a sizing element whose bindings read **only** `bounds(id)?.width`, use
`data-ziran-measure="width"` with `data-ziran-estimate={initialWidth}`. Supply
a nonnegative integer in layout pixels. Put the unique probe before its readers.
On first mount the renderer can use the estimate, then verifies the actual
width before painting. A mismatch reruns the bindings. On remount the last
measured width takes precedence. Position and height changes do not trigger
a retry for this probe. Use ordinary bounds for anchors and scroll positions.

The shared [virtual list](../modules/ui/README.md) uses these measurements to
keep long, fixed-height lists within the native scene's node limit.

Checkbox inputs accept an `indeterminate` boolean binding for their independent
mixed visual state. This is the HTML DOM property, not a content attribute.
It does not change boolean `checked` or boolean input/change payloads. The app
owns the binding; an activation's refresh applies its current value. Removing
the property resets it to false. Native checkbox CSS supports `:indeterminate`
and native accessibility exposes mixed state. Other HTML meanings of that
selector remain unimplemented.

`focus(id)` requests keyboard focus after an event's state changes have updated
the view, including newly created controls. Missing, hidden, disabled and
background modal targets do not receive focus. It requires the optional UI
host. `tabIndex={0}` includes ordinary elements in sequential focus;
`tabIndex={-1}` allows programmatic focus without a Tab stop. Positive values
precede zero/default stops in ascending order. The optional Material tabs module
uses this shared focus behavior without adding a component API to the runtime.

A control without an `id` is known by its place: the children around it, also absent
ones such as `{open && <input />}`, and the keys. It keeps its focus, text and choice
when others appear or go. In a list that changes, give the elements a `key`, as in React.
Without one the second row takes over the state of the first when the first goes.

Button contents participate in layout and paint in document order, including
image children. Their foreground and focused input colors follow their styles.

The optional UI host supports SVG `svg`, `g`, `line`, `rect`, `circle`,
`polyline`, `polygon`, `path` and `text` elements with numeric geometry, `points`, `viewBox`
(default `xMidYMid meet`), inherited `fill`/`stroke`, stroke widths, caps/joins,
and separate fill/stroke opacity. Paint attributes accept `#rgb`, `#rrggbb`,
`none` and `currentColor`. These are SVG attributes, not CSS paint declarations.
Path data supports every SVG 1.1 command, absolute and relative: `M`, `L`,
`H`, `V`, cubic `C`/`S`, quadratic `Q`/`T`, elliptical `A` and `Z`, including
repeated arguments and separate contours. Arcs support rotation,
large-arc/sweep flags, zero/negative radii and radius correction following the
[SVG endpoint conversion](https://www.w3.org/TR/SVG2/implnote.html#ArcImplementationNotes).
Native layout flattens curves and arcs with a 0.2 CSS-pixel error bound in
scene geometry.
Rectangles support `rx`/`ry` as unitless pixels, `px`, percentages or `auto`;
omitted radii derive from the other axis, with each axis clamped to half its
rectangle dimension according to [SVG 2](https://svgwg.org/svg2-draft/shapes.html#RectElement).
An explicit zero on either axis produces square corners.
`transform` on groups, shapes and `text` takes `translate`, `rotate`, `scale`, `matrix`,
`skewX` and `skewY` with plain numbers, nested as in SVG. `text` follows `text-anchor`
and `dominant-baseline`. An upright or level `line` with `shape-rendering="crispEdges"`
fills whole pixels. Group opacity and other aspect-ratio modes are not implemented;
the native host rejects them explicitly.
Shape lifecycle lives in `src/ui/svg.c`; path parsing lives in `src/ui/svg_path.c`.
Cairo stays in the optional
[graphics module](../modules/graphics/README.md). Native SVG rendering uses the
existing image placement, scrolling and embedding boundary; it adds no ZX
instructions or builtins. Chart geometry and presentation live separately in
`modules/charts/`. Clickable chart points expose button semantics and support
Enter/Space as well as pointer and accessibility activation.

`threeCanvas` and the lowercase three.js elements (`mesh`, `group`,
`boxGeometry`, `meshStandardMaterial`, `directionalLight` and others) describe
retained 3D scenes in the react-three-fiber vocabulary. Applications use the
`Canvas` component from the [three module](../modules/three/README.md).
`src/ui/scene3d*.c` validates properties, builds world matrices and raycasts
pointer events against the rendered geometry; the OpenGL ES 3 renderer lives
in the module and is linked only into programs that use `threeCanvas`. Linux
renders today; browser and Android 3D hosts are not implemented yet.

Click handlers may take no arguments or one `ClickEvent` from `ziran`
(`clientX`, `clientY`, `button`, `detail`, `shiftKey`, `ctrlKey`, `altKey`).
Pointer coordinates use the same viewport as `bounds`; keyboard and accessibility
activation have `detail: 0`. `onKeyDown` receives a `KeyEvent` with `key` and
modifier flags; `key` uses the DOM names, including `F1` to `F12`. Return
`true` to consume a key before normal control handling.
When a handler only forwards input and has no immediate visual change, set
`event.refresh = false` before returning `true` to skip its view rebuild.
The key stays consumed. Pending focus requests still take effect, and later
updates such as an `onFrame` response render normally.
A `<dialog>` that opens focuses what HTML says: its element with `autofocus`, else its
first one that takes the focus. `Dialog` of ziran/ui prefers its first text field; without
one, and always on touch screens, the dialog itself has the focus. After a dialog
opened or closed, a held Enter or Space, or a second press at once, does nothing.
Android forwards hardware keys and touch modifiers through the same host;
unconsumed text-editor keys retain the system editor behavior. These event
objects are ordinary values created by the optional UI host.

`onFrame` is an optional UI-host callback, not an HTML event. It receives a
monotonic timestamp in milliseconds. All callbacks in a frame see the same
timestamp, then the host updates the view once. Removing the element with
`when`, closing its dialog/popover, or setting `display:none` on an ancestor
stops its callbacks. `aria-hidden` does not stop visual animation. Static views
request no animation frames; desktop scheduling runs at up to 60 frames/second,
while Android and browser hosts use their display frame scheduling. A hidden
browser tab runs only the handlers of elements with
`data-background-frames="true"`, and draws nothing. The browser may slow these
calls to about one a second, so work out times from the timestamp. The
`window` wrapper does not accept this event. Handlers may omit the timestamp;
an `undefined` handler requests no frames.

On a native `<img>` with a live `ImageHandle` source, `onFrame` can return
its next handle from the same provider. The host repaints only when the
handle changes and reuses the existing geometry. Keep `src` in sync for
future renders. Return `true` for changes to geometry or other UI state.
A full update from any other callback takes precedence in the same frame.

`modules/charts/lines.tsx` renders independently normalized measurement series,
with nearest-point/segment selection, exact or percentage axes, and keyboard
navigation. Shared selection and stroke batching live in `charts/series.ts`;
series of the same color share SVG paths with separate contours. Applications
provide labels, records, selection persistence and legend controls.
