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
renderer damage regions.

## Remaining gaps (shared C core)

- Runtime-threads lane: host element refs; whole-view rebuild after each
  async step (React render counts).
- ViewTransition `onUpdate` and transition types.
- CSS engine: `position: sticky`, `box-sizing`, table display groups,
  `border-collapse`, grid track and span serialization, `animation-name`,
  background image URLs.
- SVG `<text>` (MUI StepIcon numbers).
- Image `src` URLs that are not bundled resources.
- Escape and Tab dismissal reasons for Modal, Drawer, Popover, Snackbar, Menu,
  SpeedDial; Chip delete key.
- Menu focus and keyboard navigation (after host refs).
- Native select value and keyboard; textarea autosize; label wrapping input.
- MUI Popper `document` surface in the ZX UI host.
