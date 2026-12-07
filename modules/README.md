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
| `json/` | Own-field object copying, recursive document merging and RFC 7396 merge patch |
| `storage/` | Namespaced documents and immutable account/server scopes |
| `sync/` | Optional durable outbox with coalescing and sequence acknowledgements |
| `statistics/` | Bounded sample windows, integer hundredths and circular-series cuts |
| `text/` | ASCII trimming, case comparison, strict integer parsing and UTF-8 byte lengths |
| `time/` | Gregorian arithmetic, month grids, clocks, local wall-time conversion and portable UTC text |
| `ui/` | Optional controlled dialogs, fixed-height virtual lists, visible-row calculations and numbered grids |
| `records/` | Small immutable-array helpers |
| `counter/`, `math/` | Example reusable components and functions |

`JSON.parse`, `JSON.stringify`, `parseJson`, clocks, randomness and storage
callbacks belong to the runtime API. Application schemas, wire field ordering,
commit receipts, account collection names and business rules belong to their app.

`storage/accounts.ts` captures an owner/server pair and prefixes document names
with a SHA-256 digest of the exact pair. It does not select or authenticate an
account. Empty identities fail without accessing guest documents.

`sync/outbox.ts` contains pure queue operations. Store its state in the same atomic
document as the changed records. Each changed collection/ID gets a new sequence;
repeated edits coalesce, and acknowledging an earlier sequence leaves the newer
edit queued. Payloads are opaque strings. Applications own payload schemas,
remote conflict rules, encryption and when a server response permits an
acknowledgement. The module does not connect to a server or run a background task.

`time/utc.ts` formats and parses canonical UTC timestamps using exact integer Unix
milliseconds, including dates before 1970 and after 2038. It uses Gregorian
arithmetic, with no timezone, UI or platform library. Invalid text returns `NaN`;
invalid milliseconds return an empty string. `json/patch.ts` implements RFC 7396
null removal and array replacement separately from local document merging.
