# Shared modules

These are ordinary TypeScript modules compiled into ZX images or native programs.
They do not depend on Habits. UI components use the optional UI host.

| Folder | Purpose |
| --- | --- |
| `crypto/` | UTF-8 SHA-256 |
| `charts/` | Optional bars, lines, scatter plots, target bands and selectable normalized series |
| `color/` | Clamped RGB-to-hex formatting |
| `graphics/` | Optional Cairo X11 SVG painter, excluded from non-SVG native apps |
| `formula/` | Bounded integer expression parsing, without eval |
| `i18n/` | Catalog lookup |
| `icons/` | All 127 Kryon icons, original binary sheets and stable IDs |
| `json/` | Own-field object copying and recursive document merging |
| `storage/` | Namespaced host document interface |
| `statistics/` | Bounded sample windows, integer hundredths and circular-series cuts |
| `text/` | ASCII trimming, case comparison, strict integer parsing and UTF-8 byte lengths |
| `time/` | Gregorian arithmetic, month grids, clocks and local wall-time conversion |
| `ui/` | Optional controlled dialogs, fixed-height virtual lists, visible-row calculations and numbered grids |
| `records/` | Small immutable-array helpers |
| `counter/`, `math/` | Example reusable components and functions |

`JSON.parse`, `JSON.stringify`, `parseJson`, clocks, randomness and storage
callbacks belong to the runtime API. Application schemas, wire field ordering,
commit receipts, account collection names and business rules belong to their app.
