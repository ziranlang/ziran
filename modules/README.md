# Shared modules

These are ordinary TypeScript modules compiled into ZX images or native programs.
They do not depend on Habits or a UI host.

| Folder | Purpose |
| --- | --- |
| `crypto/` | UTF-8 SHA-256 |
| `formula/` | Bounded integer expression parsing, without eval |
| `i18n/` | Catalog lookup |
| `json/` | Own-field object copying and recursive document merging |
| `storage/` | Namespaced host document interface |
| `text/` | ASCII trimming, case comparison and strict integer parsing |
| `time/` | Gregorian calendar arithmetic, clocks and local wall-time conversion |
| `records/` | Small immutable-array helpers |
| `counter/`, `math/` | Example reusable components and functions |

`JSON.parse`, `JSON.stringify`, `parseJson`, clocks, randomness and storage
callbacks belong to the runtime API. Application schemas, wire field ordering,
commit receipts, account collection names and business rules belong to their app.
