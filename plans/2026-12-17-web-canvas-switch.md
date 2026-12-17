# Web canvas switch

Web views draw through the shared WebGL 2 renderer and the C UI core in the
WebAssembly C executor, replacing the DOM view renderer. The switch is held
until the React and MUI component suites match the DOM baseline (React 83/83,
MUI 260/260, CUI 20/20) or each remaining gap is fixed in the shared C core.

## Uncommitted switch (canonical tree)

- `src/platform/web/ui.ts`, `ui.c`, `ui.h`: canvas mount, pointer, touch
  contacts, keyboard, frame loop.
- `src/platform/web/semantics.c`, `semantics.ts`: transparent accessibility
  mirror built from `a11y_build`: source tags, raw and inert attributes, text
  split around children, real layout boxes. Text fields follow Android's
  EditText model; DOM focus follows C keyboard focus.
- `src/platform/web/inspect.c`: `zx_web_ui_inspect`, exposed as
  `ziranInspect(element)` and `ziranStyle(element)` for the suites.
- `runtime.ts` `mount()` and the DOM hosts (`dialog`, `popover`, `pinch`,
  `three`, `frames`) are removed. `tools/web/build.ts`, `native.ts`,
  `runner.ts`, `preview.ts`, `installed.ts` mount the canvas view.
- Suites ported: `tests/coverage/components`, `tests/coverage/cui`,
  `tests/coverage/mui/*` (style reads through `ziranStyle`),
  `tests/ui/{pinch,floating,bindings_frame}_browser.mjs`, `tests/gpu_web_app.mjs`.

## Landed core fixes

6651bd5c2 accessibility layers, 85ead7e93 positioned inline layout, labels,
Tab, images without src; 70b3b90a5 reserved transform slots in GPU capture;
f5c974205 SVG title; f297e5041 uncontrolled inputs and textareas; 3777db1b2
renderer damage regions; fb00dc376 `onDocumentKeyDown`; cf909b46c SVG text;
0ef238086 `lh` and `field-sizing: content`; 1fcb8e595 `onClickOutside`;
a223b4160 wrapping labels as inline objects.

Suites on the held switch: CUI 20/20, React 73/83, MUI 219/260 at the last
full run, with transition visibility, SpeedDial, click-outside, Stepper, SVG
and native select passing since.

## Remaining gaps (shared C core)

- Runtime-threads lane: host element refs; whole-view rebuild after each
  async step (React render counts). Menu focus, keyboard navigation and
  dialog focus return follow its handle API.
- ViewTransition `onUpdate` and transition types.
- CSS engine: `box-sizing`, `position: sticky`, table display groups and
  `border-collapse`, grid track and span serialization, `animation-name`,
  background image URLs, `word-spacing`, GlobalStyles precedence, CSS `fill`
  on SVG children.
- Image `src` URLs that are not bundled resources, with `onLoad` and
  `onError` on every host.
- MUI Popper `document` surface in the ZX UI host; Portal container.
- Form submit with required fields; Autocomplete highlight.

## Decisions and designs

- box-sizing (coordinator, option a): CSS-correct `content-box` default.
  Today every width and height is border-box in the C layout. Before landing,
  screenshot the main Breeze, Practice and Jungle screens and the Kryon
  starters natively on private Xvfb, before and after. A shift that converges
  on the browser rendering is intended. Otherwise send `box-sizing:
  border-box` resets, with crops, to the owning sessions and land them in the
  same window as the core change. MUI CssBaseline apps must not change.
- position sticky: parse `sticky` as an in-flow position. After
  `layout_scroll_contents` applies a container's offset, and after the root
  `shift_scene(-scroll_y)`, clamp each sticky descendant whose nearest
  scrollport is that container: its top stays at or below the scrollport top
  plus `top`, and its bottom stays inside its containing block. Containers
  and the root with sticky descendants disable the retained scroll paths
  (`retained`, `can_retain_scroll`), so each scroll relayouts. Native test on
  Xvfb scrolls a list with a sticky heading.

