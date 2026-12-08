# UI components

These ordinary TSX modules use the optional `ziran/ui` host. Headless programs
do not import or link a UI host.

`animationClock` in `ui/animation` returns an elapsed-millisecond binding and a
`frame` handler for an element's `onFrame`. Time starts at its first callback.
Frames run while that element is rendered; `when` removal or `display:none` on
an ancestor stops scheduling. On reappearance, elapsed time includes the gap.
All active callbacks run before at most one reactive update. Returning `false`
marks an unchanged callback; if every callback does so, the host schedules the
next frame without rebuilding or repainting the UI. Returning void or true
requests the normal update. This lives in the optional UI host and adds no instructions, builtins or timer service to ZX.

```tsx
const clock=animationClock();
<div onFrame={clock.frame}>{clock.elapsed()}</div>;
```

`VirtualList` keeps a fixed-height document while rendering the visible rows and
two extra rows on each side. `count` is a binding; `render` receives the original
row index. Keep every row's actual content within `rowHeight`.

```tsx
<VirtualList id="entries" count={()=>entries.value.length} rowHeight={54}
  render={index=><Entry value={()=>entries.value[index]}/>}/>
```

Use a unique ID and a nonnegative integer count, with a positive integer row
height. The component measures its position through `bounds(id)` and updates
when the document scrolls or the viewport resizes. It shares the host document's
scrolling rather than creating an independent scroll area. `rowWindow` is the
pure range calculation for other fixed-height views.

Large empty spaces are split into ordinary small blocks so the native scene's
16-bit style dimensions do not limit the document's total height. Normal host
scene limits still apply to the visible rows and spacer blocks.

Ordinary containers can use `overflow:auto` or `overflow:scroll`, including
independent `overflow-x` and `overflow-y`. Constrained column flex layouts
distribute height between their children; use `min-height:0` on the shrinking
body and `flex-shrink:0` on headers and actions. The native host clips both
paint and pointer input, reveals focused controls through nested scroll areas,
and chains wheel input to an ancestor when an inner area reaches its limit.
Page Up/Down follows keyboard focus; Shift+wheel scrolls horizontally. Android
touch scrolling carries both axes. `hidden` allows focus reveal without wheel
scrolling; `clip` only clips. Give repeated scroll areas stable TSX keys so their
offsets follow the same elements during reordering. Removing an area releases
its offset. This state belongs to the optional UI host.

`gridRows(items, columns)` groups numbered choices into rows, preserving order.
Pass a positive integer column count. It has no host dependency and is shared
by the Habits color, habit-icon and reward-icon pickers.

`Dialog` is a controlled modal in the optional UI host. Give it a stable unique
ID, bindings for `open`, `label` and `width`, and an `onCancel` action that updates
application state. Its children remain ordinary TSX controls:

```tsx
<Dialog id="confirm" open={()=>confirm.value} label={()=>"Confirm"}
  width={()=>360} onCancel={()=>{confirm.value=false;}}>
  <h2>Confirm</h2>
  <button autoFocus={true} onClick={()=>{confirm.value=false;}}>Cancel</button>
</Dialog>
```

The host centers dialogs independently of document scrolling, blocks background
input and scrolling, limits keyboard focus to the active dialog, and restores
focus and document position when it closes. Escape and Android Back request
cancellation; outside presses are consumed. Tall content scrolls within the
viewport. Nested dialogs return to their parent. Native accessibility exposes
only the active modal subtree. The browser uses the HTML dialog top layer.
The underlying intrinsic is `<dialog open={...} onCancel={...}>`; handlers take
no arguments, and the application owns the open state.

For a dialog with fixed headings and actions, opt into `scrollable` and place
the long content in `DialogBody`. `DialogActions` lays out equal-width buttons:

```tsx
<Dialog id="edit" scrollable open={()=>editing.value} label={()=>"Edit"}
  width={()=>360} onCancel={cancel}>
  <h2>Edit</h2>
  <DialogBody><Fields/></DialogBody>
  <DialogActions><button onClick={cancel}>Cancel</button><button onClick={save}>Save</button></DialogActions>
</Dialog>
```

These components come from `ui/dialog`. The dialog uses the viewport's height
with a 16-pixel outer margin; its body scrolls while its other direct children
stay visible. They use ordinary CSS and the same markup in both hosts.

`Spotlight` in `ui/spotlight` composes that modal with a measured anchor, four
SVG scrim bands and a translated panel. Give it a string `id` and bindings for `open`, `anchor`,
`label`, `text`, `progress`, `previousLabel`, `nextLabel`, `closeLabel` and
`hasPrevious`, plus `onPrevious`, `onNext` and `onClose` actions. The caller owns step and persistence.
Outside presses are consumed; tapping the panel advances once. Escape closes,
Left goes back and Right/Enter advances. The next button receives initial focus.
Optional `previousIcon`, `nextIcon` and `closeIcon` element props let callers
choose their own icon module. The focus outline has eight-pixel rounded corners.
This component imports the
optional scroll provider to reveal an offscreen anchor. It schedules a bounded
frame request while revealing, then stops; there is no idle polling.
`spotlight-layout` contains the host-independent focus and panel geometry.
The panel reserves 128 pixels for its header, navigation and spacing. Body text
fits from 13 down to 12 pixels before its paragraph clips, so navigation remains
visible down to the 200 by 156 pixel minimum viewport.

`fitText(id,text,width,maximum,largest,smallest)` in `ui/text-fit` returns a
`measurements` element and a `layout()` binding with `size`, `height` and
`naturalHeight`. Construct it once in the caller, render its measurement element
in the same typography context as the displayed text, and use its selected size
and bounded height. Sizes must be positive integers with `largest>=smallest`.
Candidate paragraphs inherit the caller's font and line spacing. Their zero-height
container clips their pixels, excludes them from accessibility and pointer input,
and adds no document scroll extent. Existing bounds settling measures the candidates;
there are no frame callbacks, polling, new ZX instructions or host services.
The pure size selection policy lives in `text/fit`.

Author CSS can set a dialog's `::backdrop` background to a solid color or
`transparent` in the native host. The browser uses its CSS top layer. Native
backdrop selectors participate in specificity, variables and media rules, with
separate computed-style cache entries. They inherit custom properties and the
supported inherited styles from their originating dialog; its inline declarations
do not directly style the backdrop. Other pseudo-elements and the full range
of backdrop paint properties remain unsupported. See the
[current inheritance behavior](https://developer.chrome.com/blog/css-backdrop-inheritance).

Native `onKeyDown` handlers bubble from the focused element through its ancestors,
stopping when a handler returns true, like the browser host. Without a focused
element, the native root handler can receive the key. Escape dismisses an open
select, popover or dialog before reaching ancestor application navigation.
Android Back follows the same dismissal order, then sends Escape to the app.
Applications can handle it on their root element; returning false leaves Back
to the Android activity. This does not add lifecycle or navigation to ZX core.


`Popover` is an independently imported, controlled anchored surface. It does
not block background input, lock document scrolling or trap focus:

```tsx
import { Popover } from "../../modules/ui/popover";

<button id="help-trigger" onClick={()=>{help.value=!help.value;}}>Help</button>
<Popover id="help" anchor="help-trigger" open={()=>help.value}
  onClose={()=>{help.value=false;}} placement="bottom-end" width={280}>
  <p>Help for this screen</p>
</Popover>;
```

The anchor must exist and have a unique ID. The four placements are
`bottom-start`, `bottom-end`, `top-start` and `top-end`. The host flips to the
roomier vertical side when needed, fits the surface within the viewport, and
updates its position after scrolling and resizing. Escape, Android Back and
outside pointer presses request `onClose`; the app updates its open binding.
An outside press continues to its target. Closing restores the previous focus
when it was inside the surface. `autoFocus` on a child requests initial focus;
otherwise a component can use `focus(id)` for its own keyboard model. Long
surfaces scroll within the viewport. A popover inside a modal remains within
that modal's focus boundary.

The controlled intrinsic contract is `popover="manual"`, `popoverOpen`,
`popoverAnchor`, `popoverPlacement` and the zero-argument `onDismiss` close
request. The browser uses `showPopover`/`hidePopover`; native uses its top layer.
These host attributes are explicit framework controls. HTML automatic/hint
popovers, `popovertarget` and the imperative HTML popover API are not implemented
by the native engine. This component does not claim full HTML popover coverage.

`Tooltip` in `ui/tooltip` is a controlled, noninteractive point label using the
same manual popover host. Give it unique `id`, `anchor` and `within` element IDs;
`point()` returns coordinates relative to the anchor. `open()` and `text()` own
its content, and `onClose` clears the caller's state on dismissal. It measures
its text and positions above or below the point inside the containing element
and viewport, without taking focus or intercepting pointer input.


`dragGesture` in `ui/drag` tracks one captured primary pointer. Connect its
`start(id, event)`, `move`, `release`, `cancel` and `click(id, event)` handlers to
an ordinary control, and render an `onFrame={drag.frame}` element only while
`drag.active.value` is nonempty. Read `moving` and `point` for a floating face.
Callbacks separate `tap(id)`, `move(id, point)` and `drop(id, point)`; applications
own target hit testing, persistence and cancellation on screen changes.

Unchanged hold and stationary-drag frames skip rendering. Mouse and pen
gestures lift after six pixels. Touch gestures pan until a
stationary 600-millisecond hold lifts them. An optional `edge()` viewport range
adds document autoscroll after 150 milliseconds within 48 pixels of an edge.
This component imports the optional `scroll` provider; it adds no core opcode.
`PointerEvent.pointerType` is `mouse`, `touch`, `pen` or an empty unknown type.
`onPointerMove` also runs without pointer capture and bubbles through ancestors.
`onPointerEnter` and `onPointerLeave` run once for each entered or left ancestor,
without bubbling. Returning `false` from these three handlers skips refreshing
an unchanged view; return void or true when the handler changes displayed state.
CSS hover/focus changes still refresh the native view independently.
Captured movement keeps the capture target and its ancestors; release or
cancellation reconciles boundary events with the pointer's current location.
Keyboard and accessibility clicks have detail zero; ordinary pointer clicks do
not repeat the release action.

A `Popover` can take `position={()=>({x,y})}` instead of an anchor. Coordinates
are viewport pixels; both must be finite signed 32-bit values, truncated toward
zero. Positioned surfaces follow the point and are clipped by the viewport.
`width` also accepts a binding. Use `pointer-events:none` on a drag preview to
let input reach the controls underneath. Native CSS inherits this property;
children can restore `auto`, while keyboard activation remains available.


`TimePicker` in `ui/time-picker` is an independently imported clock control.
Values are minutes since midnight (0–1439); -1 means no selection. Its pure
clamping, column selection, wrapping and centering functions live in
`time/picker` and do not import the UI host.

Create one `timePickerState()` from `ui/time-picker-state` per control in the
caller, outside reactive child expressions. Pass it through `state={()=>picker}`.
For a dynamic list, retain states by a stable field ID and reset them when a new
form opens. The state module has no UI import or stylesheet. The other required
props are `id`, `label`, `value`, `onChange`, `now`, `hourLabel` and `minuteLabel`;
all labels and the current value/time are bindings. Optional `nowLabel`,
`clearLabel` and `doneLabel` bindings enable those actions. `placeholder` and
`disabled` are optional bindings too.

The anchored surface shows up to five hour/minute rows, adapting to the
available height. Vertical wheel input, captured row dragging and scrollbar
thumb dragging scroll without choosing a time. Tapping a row chooses it.
Up/Down opens the field without choosing a value, then steps the active column;
Left/Right switches columns. Hours and minutes wrap independently. Escape and
Enter close while retaining the value; Tab closes and continues focus travel.
Clear removes the value and closes; Now chooses and centers the current time;
Done closes. Rows move by individual pixels within a clipped viewport. Wheel
input glides to its accumulated target; a captured drag can release into bounded
momentum. Pixel, line and page wheel units retain their magnitude. Hovering a
row never scrolls it. Choosing a value, closing or starting another gesture
stops the previous motion. Idle and closed pickers request no animation frames.

`ui/scroll-motion` contains the reusable integer-pixel motion policy without a
UI host, timer or stylesheet. Keep a `scrollMotion()` state per scroll axis.
Use `scrollTo` for immediate positioning/cancellation, `scrollGlide` for wheel
targets, and `scrollBegin`/`scrollDrag`/`scrollRelease` for a captured gesture.
While `phase` is active, call `scrollFrame` with a monotonic timestamp in
milliseconds and the current maximum offset. Its result says whether pixels or
scheduling changed. Offsets, deltas and bounds are finite pixel values; bounds
are nonnegative. The caller owns frame scheduling and stops when phase is idle.
