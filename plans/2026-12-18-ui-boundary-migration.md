# Separating UI components from the Ziran host

Proposed on 18 December 2026. Source review at `289955835`, with `ziran/love`
`f531c094` and `ziran/ui` `d280393`. This is a plan. It changes no runtime API.

## Goal and scope

An application should be able to change a component by updating its UI package.
The host should provide the same layout, input, accessibility and drawing services
whether a view comes from TSX, a C99 module or a game using `love.ui`. Keep one
portable `.zx` image and preserve the existing rendering and input behavior of raw
HTML controls, including applications that never import `ziran/ui`.

The first measurable goal is to remove the LÖVE adapter's dependency on private
UI state. Then move reusable component policy into `modules/ui` wherever the
consumer tests establish that it belongs there. Count removed private dependencies
and duplicated policies. A line-count target would reward moving essential host
code into an application package.

Shovey's campaign benchmark measures a different path. Keep its stock LÖVE and
ZX launch-to-exit measurements separate from the UI checks below.

## Source audit

| Area                                                                         | Current behavior                                                                                                       | Intended owner                                                                                                  |
| ---------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| `src/ui/tree.c`, `tree.h`, `src/elements.h`                                  | Define element IDs, read attributes and traverse the document. The web inspector and accessibility code also use them. | Host. Preserve tag numbering and node identity.                                                                 |
| `src/ui/css/`, `html/`, `layout/`, `text_*`, `svg*`, `pointer.c`, `damage.c` | Compute style, measure text, resolve layout, route input and update the painted scene.                                 | Host, with narrow services for consumers.                                                                       |
| `modules/ui/surfaces.c`, `dialog.tsx`, `popover.tsx`                         | Build dialog, popover and tooltip elements, bind properties and callbacks, and apply CSS.                              | Portable components. Keep the existing C99 bodies and typed entries.                                            |
| `src/ui/dialog.c`, `popover.c`                                               | Enforce modal input rules, restore focus, position layers and retain scroll state.                                     | Host. A dialog component depends on these operations. Deleting the host implementation would break it.          |
| `src/ui/range.c`, `range_values.c`, `choice.c`, `gauge.c`, `select.c`        | Implement native control semantics, state and painting. `src/accessibility.c` and the web provider consume this state. | Keep native behavior in the host. Extract only policies with a demonstrable shared use and one source of truth. |
| `src/ui/radial_gauge.h`, `src/platform/android/zx_host.c`                    | Exchange an in-process drawing payload with the Android provider.                                                      | Keep the payload private to the provider boundary. Component styling can use portable values.                   |
| `src/ui/scene3d*`, `modules/three`                                           | Contain scene layout, math and rendering code with different consumers.                                                | Audit separately. Record the callers and ownership of each operation before proposing a move.                   |

### How LÖVE uses the host

A game owns its main loop. When it opens a Ziran view, `modules/love/ui.c` builds
its window with `zx_ui_element`, forwards events and advances UI frames.
`ui_platform.c` measures with the game's fonts and `ui_paint.c` paints the scene.
Both `ui.c` and `ui_platform.c` include `zx/ui/internal.h`. That header exposes
`Bundle`, input state, dropdowns and overlay stacks. A check for direct includes
of `ui/select.h` alone would miss this dependency.

## Work that can proceed independently

1. **Host interface.** Inventory the operations below in `src/zx/ui.h` and
   `src/zx/ui/`. Write tests for the existing behavior before changing access.
   Keep the interface optional so a headless runtime never initializes a window.
2. **Component behavior.** Cover the controls in the table below using
   `modules/ui`, `examples/account-forms`, `examples/material-gallery` and
   `examples/cui-gallery`. Compare a raw element with the composed component.
   This work can start without changing the host interface.
3. **Dependency checks.** Record the include graph and existing exceptions in
   the source checks. Prepare a failing fixture for a private include, including
   one hidden behind a local header. Keep the fixture outside shipped sources.
4. **LÖVE adapter.** Once the host interface is agreed, change `modules/love`
   and its tests. Coordinate changes to the shared headers with the host work.
   The integration step owns package pins and generated output.

## Implementation order

### 1. Establish a baseline

Record the compiler revision, module pins, fonts, viewport, device scale and
input sequence. Save the passing, failing and untested API inventories separately.
Capture both narrow and wide layouts on a private display. Record the event log,
accessibility tree and focused element alongside each image. Use identical inputs
and a fixed frame time for comparisons. Keep evidence outside the checkout.

### 2. Replace private access in the LÖVE adapter

| Access in `modules/love`                         | Change                                                                                                                                          | Regression to catch                                                                                           |
| ------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| `zx_ui.focused_input`                            | Reuse `zx_ui_focused_input()` and check its empty-string result. Verify the handling of anonymous fields first.                                 | Keyboard appears on focus and closes on blur or view teardown.                                                |
| `zx_ui.bundle->scene`, cursor and font stacks    | Offer read-only access to the current paint data and font lookup. Define validity through the current paint call. Keep ownership with the host. | Resizing, font changes and closing a view never reuse stale scene data.                                       |
| `dropdown.open` and `popovers.count`             | Ask the host whether an outside press should be delivered. Let the host choose the layer to dismiss.                                            | Outside clicks dismiss exactly one eligible layer and otherwise reach the game.                               |
| Writes to `pointer` and reads of `pointer.valid` | Express drag start, position and cancellation using host events. Preserve the original press position when a touch crosses the drag threshold.  | Taps, scrolls, captures and cancelled gestures produce the same events in the same order.                     |
| `paste_target` and `zx_ui_input_insert`          | Let the host consume a pending paste, validate focus and clear the request. The provider supplies clipboard text.                               | A focus change, empty clipboard or repeated callback never inserts into the wrong field or frees state twice. |

Reuse `src/zx/ui.h` and `src/zx/ui/builder.h` where possible. Add the smallest
missing operations to the optional host interface. Keep mutable `ZxUi` and
`Bundle` internals private. Remove both private includes after migrating their
callers. Exercise open, draw, resize, input, close and reopen in the same process.

### 3. Separate component policy one control at a time

Start with the existing dialog and popover pair. Trace each candidate from the
component call through host dispatch, paint and accessibility. For each policy,
record its inputs, expected result, second consumer and current source. Reuse the
existing C99 implementation following [module guidance](../modules/compatibility.md).
If raw elements need the same rule, retain a single implementation callable by
both paths without introducing a host dependency on the component package.

| Order | Candidate                               | Behavioral checks                                                                                                   |
| ----- | --------------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| 1     | Dialog, tooltip and popover composition | Escape, outside press, nested modals, focus return, anchor movement, clipping and retained wheel scroll.            |
| 2     | Range and choice bindings               | Fractional steps, invalid bounds, keyboard and pointer agreement, radio exclusivity, controlled values and removal. |
| 3     | Gauge presentation                      | Meter thresholds, indeterminate progress, labels, accessible values and provider scaling.                           |
| 4     | Select and menu composition             | Type-ahead, repeated labels, disabled options, pointer scrolling, keyboard commit, cancel and focus restoration.    |

Keep component code in the existing `ui` package, use `components.h` for
construction and keep styles in CSS. Preserve callback identity and public names.
For a changed export, update the typed C99 registration and regenerate declarations
with `npm run bindings`. Remove any superseded policy in the same change. If a
candidate is purely host behavior, document the evidence and leave it in place.

### 4. Enforce the boundary and integrate

- Resolve include paths from module translation units through local headers.
  Reject access to `src/zx/ui/internal.h` and private widget state. Exercise direct,
  relative and indirect violations and a valid public builder include. Add the
  check to `make check` and document the public interface in the module guide.
- Run the local checks below one heavy suite at a time. Verify the same portable
  image on native Linux and the web provider. Exercise Android if a provider
  payload changes. Compare identical inputs and investigate every visual or event
  difference before advancing.
- Commit each verified dependency before updating its parent pin. Check affected
  transitive consumers against those exact revisions and regenerate the core
  directory with `npm run site:core` for module changes. If a step regresses a
  consumer, isolate the failing case and revert only that step and its pins.
  Keep the regression test and preserve unrelated work.

## Verification and exit criteria

| Check                                                                                                                       | Evidence required                                                                                                                                                                                   |
| --------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `make check`, `npm run check:core`, `npm run bindings:check`                                                                | Source checks pass, exports match declarations and a deliberately invalid private include is rejected.                                                                                              |
| `npm run coverage:ui`, `npm run coverage:love`                                                                              | Compare React, MUI, CUI, CSS and LÖVE inventories by API name. No previously passing case fails or disappears. Add an explicit `love.ui` consumer for behavior outside the upstream LÖVE inventory. |
| `tests/ui/floating_native.c`, `tests/ui/floating_browser.mjs`, `tests/ui/scroll_frame.py`, `tests/ui_select_pointer_test.c` | Run the affected fixtures with their harnesses. Compare focus, event order, hit targets, accessibility, scroll retention and narrow and wide captures.                                              |
| Header and consumer audit                                                                                                   | Neither LÖVE source includes the internal header or directly mutates host fields. Raw controls still work without importing `ziran/ui`. Headless builds remain free of UI dependencies.             |

The final report should identify the policies moved, the host operations retained,
the tested consumers and the exact module revisions. Record the `scene3d` audit
separately from any proposed implementation. No change to the ZX instruction set
or image format is needed for this plan.
