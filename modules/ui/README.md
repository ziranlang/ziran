# UI components

These ordinary TSX modules use the optional `ziran/ui` host. Headless programs
do not import or link a UI host.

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
