# UI components

These ordinary TSX modules use the optional `ziran/ui` host. Headless programs
do not import or link a UI host.

`animationClock` in `ui/animation` returns an elapsed-millisecond binding and a
`frame` handler for an element's `onFrame`. Time starts at its first callback.
Frames run while that element is rendered; `when` removal or `display:none` on
an ancestor stops scheduling. On reappearance, elapsed time includes the gap.
All active callbacks run before a single reactive update. This lives in the
optional UI host and adds no instructions, builtins or timer service to ZX.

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
