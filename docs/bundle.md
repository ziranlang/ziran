# Ziran bundle format

A compiled image for the Ziran runtime. Application images contain identity,
app metadata, embedded images, a scene tree, styles and handler bytecode.
Library images contain the module identity and exported functions. The runtime
computes layout and paints applications; there are no absolute coordinates in
the UI.

## Container

Little-endian.

```
"ZX01" or "ZXL1"  4 bytes magic; ZX01 is an app, ZXL1 is a library
u8 version        5 for apps, 2 for libraries
u8 reserved[3]    zero
records...         tag-prefixed
0xFF              end
```

## Records

| tag | record | payload |
|---|---|---|
| 0x02 | WINDOW | u16 w, u16 h, u32 bg, str title |
| 0x03 | ELEM | u8 tag, u16 style id, str text, u8 nslots, slots..., u8 event, u8 has_arg, [u32 arg], u8 has_when, [u16 len, code], u8 sem_tag, [SEM], u16 nchildren, children... |
| 0x04 | DATA | u8 slot, u32 initial interpreted as i32, str key |
| 0x05 | STATE | u8 slot, u32 initial interpreted as i32 |
| 0x06 | HANDLER | u8 event, u16 len, code |
| 0x07 | STYLE | u16 flags, fields per flag (see below) |
| 0x08 | ARRAY | u16 base slot, u16 count |
| 0x09 | SEM | u8 count, attributes... |
| 0x0A | TEXT | u16 style id, str text, u8 nslots, u8 slots[nslots] |
| 0x0B | APP_ID | str module/application id |
| 0x0C | IMPORT | str alias, str id (kind resolved from the referenced image) |
| 0x0D | EXPORT | str name, u8 public, u8 string-parameter mask, u8 arity, u16 len, code |
| 0x0E | META | u8 count, then each `u8 key_len`, key, `u8 value_len`, value |
| 0x0F | ASSET | u8 kind, u8 image format, u32 len, image bytes |
| 0xFF | END | — |

Strings are `u16 length` followed by bytes. META keys and values are `u8
length` followed by UTF-8 bytes. APP_ID, imports and metadata form a prefix
that packagers can inspect without decoding the UI. Image kinds are 1 icon and
2 social image; image formats are 1 PNG, 2 JPEG and 3 WebP. A bundle carries at
most two images, each at most 192 KiB, up to 64 unique metadata keys, 64-byte
keys and 256-byte values. APP_ID must be non-empty and use module-ID segments.

A bundle with no WINDOW record is a **script**: its HANDLER with event 255
(`EVENT_ENTRY`) is the entry point, run once at load. GUI bundles always
carry a WINDOW.

Library version 2 exports include a parameter mask: bit `i` is set when argument
`i` is a string. Calls accept at most four arguments. The export kind is 1 for
numeric results and 2 for string results. The scene CLI resolves dependency
images before compiling calls so argument and result kinds come from those
signatures. Version 1 libraries must be rebuilt.

### ELEM

`u8 tag`, `u16 style id`, `str text`, `u8 nslots`, `u8 slots[nslots]`,
`u8 event`, `u8 has_arg`, then when 1 a `u32` click argument (the handler
parameter, pushed by `OP_ARG`); then `u8 has_when`, then when 1 a `u16 len`
and `len` bytes of `when` bytecode; then a semantic tag byte; then
`u16 nchildren` and pre-order children. `text` is the compact native paint
string with `%d` for each slot and `%%` for a literal percent. `event` is 255
when there is no click handler. The runtime evaluates `when` before layout
and hides the element and its subtree while it evaluates to zero.

Children are either ELEM or TEXT records. TEXT preserves literal source text
and dynamic expression nodes in source order; it has no event, semantic
metadata, or children. ELEM additionally preserves semantic inline elements
such as links and labels. Layout paints the parent's flattened `text`; the
semantic tree traverses the actual child records without painting them twice.

### SEM attributes

A non-zero SEM tag is followed by `u8 count` (at most 16). Each attribute is
`u8 key`, `u8 type`, then a typed value:

| type | value |
|---|---|
| 0 STRING | str |
| 1 BOOL | u8 0 or 1 |
| 2 INT | u32 (interpreted as i32) |
| 3 CODE | u16 len, handler bytecode; evaluated as a boolean/int when read |

Keys are the ordered enum in `src/bundle_format.h`: identity and relations
(`id`, `role`, `href`, `for`, `alt`, `title`, `aria-label`,
`aria-labelledby`, `aria-describedby`, `aria-details`, `aria-controls`,
`aria-owns`, `aria-activedescendant`), control values (`value`,
`placeholder`, `name`, `type`, `target`, `rel`, `lang`, range value fields),
naming/state (`aria-valuetext`, `live`, `current`, `pressed`, `orientation`),
and booleans (`aria-disabled`, `aria-checked`, `aria-expanded`,
`aria-selected`, `aria-required`, `aria-hidden`, `readonly`, `disabled`,
`checked`, `required`). This compact representation keeps the meaningful
inline element and its attributes instead of flattening it into paint text.

The accessibility model infers roles from tags (`a` to link, `label` to
label, headings, lists/tables/forms, etc.); an explicit `role` wins. Boolean
state expressions are evaluated with current state, so `aria-disabled`,
`aria-expanded`, and similar attributes update after handlers run. Names,
relationships, values, bounds, focus, actions and live regions are exposed by
the native accessibility bridge described in `src/accessibility.h`.

Within the active accessibility tree, names include explicit `label for`
associations and the first labelable control inside an enclosing `label`.
Multiple labels are combined in tree order, including text inside unnamed
wrappers. A nonempty `aria-label` takes precedence over native labels;
`aria-labelledby` resolves whitespace-separated IDs in the declared order,
ignores missing and repeated references, and takes precedence over both.
References use the target's name or descendant text without following another
`aria-labelledby` chain. A self reference can therefore include its own
`aria-label`. Composed names normalize whitespace and retain complete UTF-8
characters within the 255-byte name limit.

This shared model is consumed by the Android accessibility bridge. It does not
provide a Linux AT-SPI bridge or resolve references to nodes omitted from the
active accessibility tree.

### STYLE records

The packer computes final styles (attributes plus compile-time CSS) and
emits each unique style once, at most 256 per bundle; elements reference a
style by u16 id. Payload: `u16 flags`, then each flagged field in order:

| bit | field | payload |
|---|---|---|
| 1 | margin | 4 × i16 (top, right, bottom, left) |
| 2 | padding | 4 × i16 |
| 4 | width | u8 mode, i16 value |
| 8 | height | u8 mode, i16 value |
| 16 | bg | u32 color |
| 32 | color | u32 text color |
| 64 | size | u8 font size |
| 128 | display | u8 |
| 256 | direction | u8 |
| 512 | justify | u8 |
| 1024 | align | u8 |
| 2048 | gap | i16 |
| 4096 | grow | u8 |
| 8192 | radius | u8 |
| 16384 | border | u8 |
| 32768 | border color | u32 color |

Width/height modes: 0 auto, 1 px, 2 percent. Display: 0 default, 1 block,
2 flex, 3 none. Direction: 0 row, 1 column. Justify: 0 start, 1 center,
2 end, 3 space-between, 4 space-around. Align: 0 start, 1 center, 2 end,
3 stretch.

### Tags

Tag ids and defaults come from `src/elements.h`, the single registry shared by
the packer and runtime. It covers the HTML tag set: document/semantic blocks,
headings, text and inline tags, links, lists, tables, form controls, and media.

Kinds:

- `NONE` — not rendered (`head`, `script`, `meta`, `title`, …)
- `BLOCK` — stacks children vertically
- `INLINE` — flattened into the parent block's text at pack time
- `BUTTON` — intrinsic box with label and click event
- `BR` / `HR` — line break / rule
- `IMG` — placeholder box
- `INPUT` — placeholder box with a `value` string
- `ROW` / `CELL` — horizontal row and table cell

## Handler bytecode

Stack machine, ends at `0xFF`:

| op | name | operand |
|---|---|---|
| 0x01 | PUSH | i32 |
| 0x02 | LOAD | u8 slot |
| 0x03 | ADD | — |
| 0x04 | SUB | — |
| 0x05 | STORE | u8 slot |
| 0x06 | INC | u8 slot |
| 0x07 | PRINT | u16 len, bytes, u8 nslots, slots |
| 0x08 | JMP | u16 target |
| 0x09 | JZ | u16 target (pops) |
| 0x0a-0x0f | LT LE GT GE EQ NE | pops b, a; pushes a OP b as 1/0 |
| 0x10-0x12 | MUL DIV MOD | pops b, a; DIV/MOD by zero abort |
| 0x13 | NOT | pops, pushes !v |
| 0x14 | NEG | pops, pushes -v |
| 0x15 | TODAY | pushes days since 1970-01-01 (UTC) |
| 0x16 | LAND | pops b, a; pushes a && b |
| 0x17 | LOR | pops b, a; pushes a || b |
| 0x18 | ARG | pushes the click argument |
| 0x19 | LOADX | pops idx, base; pushes state[base + idx] |
| 0x1a | STOREX | pops v, idx, base; state[base + idx] = v |
| 0xFF | END | — |

PRINT writes the bytes as one line to stdout; each `%d` in the bytes is
replaced with the referenced slot's current state value.

Jumps target absolute code offsets. `when` bytecode reuses this machine; its
stack top at END is the visibility flag.

## State files

Bundle files opened from disk persist state to `<bundle>.state`:
`"ZIRS"`, u8 version 1, u16 nstate, then nstate × i32 LE. It is written
atomically (temp file + rename) after any handler that changes state and
loaded at startup when nstate matches the bundle. Scripts and memory
bundles do not persist.

## Layout and paint

The runtime lays out the tree top-down:

- default flow is block: children stack vertically inside the parent's
  content box,
- a node with `display: flex` lays its children along `direction` (row or
  column), spacing them with `gap`, distributing free space per `grow`, and
  aligning with `justify` / `align`,
- margin and padding (per side), explicit width/height (px or percent), or
  auto,
- text wraps on spaces inside the content width using the X core font metrics,
- `button` is an intrinsic box: label from its text, padding, background,
  border, corner radius, click event; width/height auto from the measured
  label,
- rectangles and buttons paint with corner radius and border width/color,
- `br` advances a line, `hr` draws a rule.

The paint scene contains rectangles (backgrounds), text lines, and buttons.
No grid, image decoding, editable inputs, table spans, or scrolling yet.

## Hot reload

The runtime watches the bundle mtime and reloads in place. `run.sh` watches
the source `.tsx` and re-packs it. State slots are carried across reloads when
the slot still exists.
