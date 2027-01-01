# Shared modules

**Adding or extending a module?** Start with [the contributor guide](compatibility.md).
Search [shared C99 implementations and their consumers](https://ziran.run/core)
before writing code. [catalog.json](catalog.json) records each package’s role.

Each SDK module has its own Git history. This checkout pins the versions that
work together, including the shared UI helpers and the host contracts.
See [repository boundaries](repositories.md) for checkout and update commands.

Publish [typed C99 exports](../docs/c99.md#typed-exports-and-generated-bindings)
through the module’s C entry. C99, TypeScript, JavaScript, Lua, Python and Java share the same portable ZX implementation.
Generate editor declarations from the entry. During migration, keep any TypeScript
wrapper thin. Build UI components in C with `zx_ui_element` and keep CSS as resources.

Modules that still contain TS logic are being ported to C (see
`https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/2026-12-09-lua-love-shovey.md`, Phase 6b). Modules don't depend on
Habits, and UI components use the optional UI host.

| Folder | Purpose |
| --- | --- |
| `app/` | Optional identification, frame, command, Save and Back request/reply protocol |
| `argon2id/` | Optional asynchronous password derivation with native/Android OpenSSL and browser providers |
| `asm/` | GNU AT&T and Intel x86-64 source to relocatable ELF64 objects, with macros, labels and unwind information |
| `assets/` | Optional app files opened by path at run time, as resources usable like imported files |
| `audio/` | Optional sound playback: imported Opus and WAV files as mixed voices, PulseAudio output on Linux |
| `avif/` | Optional AVIF image decoding for Linux image hosts, linked only into programs with AVIF resources |
| `bytes/` | Byte-array validation, hexadecimal and Base64 codecs, URL percent encoding and IEEE 754 binary16, binary32 and binary64 storage |
| `cpp/` | Preprocess assembly sources with target defines, conditional groups and nested header includes. See the [C99 API](cpp/cpp.h) and [ZX example](../examples/core/cpp). |
| `crypto/` | SHA-256, HMAC/HKDF-SHA-256, IETF/XChaCha20, Poly1305 and authenticated encryption |
| `csv/` | Delimited text in C: CSV and tab-separated clipboard cells, with quoted fields, doubled quotes and embedded line breaks |
| `duckdb/` | DuckDB date, time, timestamp, HUGEINT and SQL null operations through [duckdb.h](duckdb/duckdb.h) |
| `charts/` | Optional bars, lines, scatter plots, daily averages, target bands, selectable normalized series and shared hover/tap labels |
| `clipboard/` | Text clipboard, file lists with copy or cut intent and file drag and drop through the UI platform |
| `desktop/` | Rooted file handlers, URI launch, system icons, thumbnails, volumes and independent windows |
| `mysql/` | MySQL client hex encoding and connection-free string escaping through [mysql.h](mysql/mysql.h) |
| `namespace/` | Headless paged directories, file identity, watches, binary streams, Trash and cancellable jobs |
| `javascript/` | Portable ECMAScript Math and Object compatibility over shared C99 cores |
| `ocr/` | Real OCR word bounds, ISO date registration and bounded C99 original-ink geometry tracing |
| `pcre2/` | Unmodified upstream PCRE2 regular expression compiler and matcher for 16-bit Unicode text, linked into every runtime for JavaScript RegExp |
| `pdf/` | Sheet previews and PDF export for ruled documents and illustrated books on Linux and Android |
| `color/` | Clamped RGB-to-hex formatting and RGB, HSV, HLS and YIQ conversions |
| `ed25519/` | Ed25519 signing and verification for compatibility with older clients |
| `elf/` | Write x86-64 ELF64 relocatable objects with [C99 section, symbol and relocation arrays](elf/ziran_elf.h) or [a single function from machine code](../examples/core/elf). |
| `files/` | Optional system text-file import/export, bounded UTF-8 I/O and cancellation |
| `graphics/` | Portable C99 WGSL and GLSL shader validation, image handles and optional Cairo X11 SVG painting |
| `gnumeric/` | Native CSV, ODS, XLSX and Gnumeric import, CSV, ODS and Gnumeric save, plus the portable editing model using `csv` and `formula` |
| `spreadsheet/` | Portable workbook engine with formulas, looks, undo, charts and file I/O of its own, using `csv`, `formula` and `zip` |
| `host/` | Optional host-service registry and provider contract |
| `http/` | Asynchronous UTF-8 HTTP, cancellation, bounded responses and configurable [MIME databases](http/MIME.md) |
| `formula/` | Bounded integer expressions without eval, plus spreadsheet cell references in C: lookup, copy, structural edits, sheet renames, column names, decimal patterns and fifteen-digit number text |
| `i18n/` | Catalog lookup |
| `icons/` | All 62 Kryon UI icons, original lossless sheet and stable IDs |
| `gdx/` | [libGDX compatibility](../docs/libgdx.md) via portable math, game and audio bindings |
| `gtk3/` | [GTK 3 icon and tree view hit testing, selection and widget state](gtk3/README.md) |
| `libpq/` | PostgreSQL bytea escaping, decoding and multibyte character lengths through [libpq-fe.h](libpq/libpq-fe.h) |
| `love/` | LÖVE 11 game API in C for Lua and TypeScript: OpenGL ES 3 graphics, FreeType text, window, input, timer and files |
| `lua/` | Lua language semantics for ZX programs: numeric coercions and standard library entries |
| `json/` | Own-field object copying, raw object members, recursive merging and RFC 7396 merge patch |
| `kanban/` | Folder-of-cards kanban boards in C: human-readable card files, atomic no-replace moves, race-safe pick-up, inotify watching and the `kanban` command-line tool |
| `math/` | Numeric helpers, vectors, geometry, physics and dense linear algebra including LU, Cholesky, QR, SVD and eigenvalue routines in `ziran_linalg.h` |
| `mesh/` | Optional Mesh account-key and encrypted-backup codecs, current challenge/login protocol, scoped sessions and explicit cancellable HTTP operations |
| `mldsa44/` | Optional native, Android and browser ML-DSA-44 key generation, public-key derivation, signing and verification |
| `mui/` | Material components for TSX, configurable palettes and typography, spacing, density, selection controls, progress, accordions, keyboard tabs/menus, surfaces and elevation |
| `migrate/` | Optional one-time reading of an app's earlier data folder, for carrying saves over |
| `paint/` | Optional coloring pages: fills that stop at the lines, stencil layers, pencil, undo, documents, sharp vector outlines and PNG/PDF export |
| `place/` | Optional time zone and its city from the system zone table, for weather or daylight without a location request |
| `print/` | Submit PDFs to the system printer, open saved files and collect booklet passes. Uses `pdf/` for preview and export |
| `numpy/` | C99 compatibility for `numpy`, `numpy_linalg` |
| `pillow/` | C99 compatibility for `pil` |
| `python/` | Python intrinsic bindings, buffers, streams, JSON strings, exceptions, hashes, HMAC, slices and [MIME compatibility](python/MIMETYPES.md) |
| `python-argparse/` | C99 compatibility for `argparse` |
| `python-binascii/` | C99 compatibility for `binascii`, `base64` |
| `python-codecs/` | C99 compatibility for `codecs`, `encodings` |
| `python-collections/` | C99 compatibility for `collections`, `heapq`, `bisect`, `queue`, `simple_queue` |
| `python-colorsys/` | C99 compatibility for `colorsys` |
| `python-compression/` | C99 compatibility for `zlib`, `gzip` |
| `python-contextvars/` | C99 compatibility for `contextvars` |
| `python-csv/` | C99 compatibility for `csv` |
| `python-datetime/` | C99 compatibility for `calendar`, `datetime` |
| `python-difflib/` | C99 compatibility for `difflib` |
| `python-html/` | C99 compatibility for `html` |
| `python-io/` | C99 compatibility for `io`, `pyio` |
| `python-itertools/` | C99 compatibility for `itertools`, `functools`, `operator` |
| `python-keyword/` | C99 compatibility for `keyword` |
| `python-pathlib/` | C99 compatibility for `pathlib`, `os_path`, `stat`, `genericpath`, `fnmatch` |
| `python-random/` | C99 compatibility for `random` and `secrets` |
| `python-re/` | C99 compatibility for `re` |
| `python-shlex/` | C99 compatibility for `shlex` |
| `python-statistics/` | C99 compatibility for `statistics` |
| `python-string/` | C99 compatibility for `formatter`, `textwrap` |
| `python-struct/` | C99 compatibility for `struct` |
| `python-urllib/` | Python `urllib.parse` results, URL joining and query strings using `text` for URI paths and `bytes` for percent encoding |
| `pyyaml/` | C99 compatibility for `yaml` |
| `requests/` | C99 compatibility for `requests` |
| `tkinter/` | C99 compatibility for `tkinter`, `tkinter_ttk`, `tkinter_messagebox` |
| `raylib/` | C99 raylib software rendering, images, text, input and data operations, plus raygui immediate-mode controls |
| `raster/` | Optional pixel canvases with text drawn by the platform fonts, shown through runtime image providers |
| `react/` | React-style function components, keyed children, hooks and element helpers compiled to ZX. See the [Material UI example](../examples/react/main.tsx). |
| `rpc/` | Optional reply envelopes, explicit service statuses and nonempty revision receipts |
| `scroll/` | Optional immediate integer-pixel document scrolling during UI handlers |
| `storage/` | Optional atomic document read/write/removal and immutable account/server scopes |
| `sync/` | Optional outbox with sequence acknowledgements and complete-download inbox staging |
| `sql/` | The C99 code that `sqlite`, `libpq`, `mysql` and `duckdb` share: [calls to native libraries, buffers, result memory and numbers as text](sql/README.md) |
| `statistics/` | Sample windows, circular-series cuts, moments, covariance and correlation matrices, density kernels and the MT19937 generator |
| `terminal/` | Headless VT emulation, scrollback and search, a session controller and a typed [TerminalView with Find](../examples/terminal/main.tsx) |
| `ip/` | IPv4, IPv6, CIDR, DNS answers and bounded network message codecs |
| `tcpip/` | lwIP 2.2.1 TCP streams, UDP datagrams and raw IPv4/IPv6 packet I/O |
| `text/` | URI splitting and path resolution, regular expression matching, ASCII trimming, case comparison, integer parsing, numbered placeholders, UTF-8 codecs, balanced concatenation and bounded font-size selection |
| `three/` | Optional react-three-fiber style 3D scenes: meshes, geometries, materials, lights, cameras, shader materials and raycast pointer events, drawn with OpenGL ES 3 |
| `theme/` | Optional live GTK, Android and browser system appearance, semantic color pairs, fonts and accessibility preferences |
| `time/` | Gregorian arithmetic, month grids, clocks, duration labels, picker policy, local wall-time conversion and UTC/RFC 3339 codecs |
| `ui/` | Optional controlled dialogs, anchored/positioned popovers, tooltips, clock pickers and captured drag gestures, fixed-height virtual lists, visible-row calculations and numbered grids |
| `wasm4/` | WASM-4 C cartridges for ZX with four-color graphics, input, sound and saves. See [Star Drift](../examples/wasm4). |
| `x25519/` | X25519 key agreement for existing protocols |
| `records/` | Immutable-array helpers and stable lexicographic ordering |
| `process/` | Read-only argv, environment and executable path plus fork/exec/poll helper children |
| `counter/` | Example reusable counter component |

`JSON.parse`, `JSON.stringify`, `parseJson`, clocks, randomness and scalar data
callbacks belong to the runtime API. Document storage uses an optional provider. Application schemas, wire field ordering,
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

`sync/inbox.ts` stages paginated downloads in memory until the final page. It
checks cursor continuity and version progression, rejects cursor cycles and
coalesces repeated collection/ID pairs. Its snapshots own their data. There is no
fixed record limit. Applications validate their page format and apply the complete
snapshot with records, acknowledgements and the server version in one atomic write.

`records/order.ts` returns positions in stable lexicographic order without
changing the input keys. Applications can sort rows without comparator callbacks
or a dependency on a database or UI host.

`time/utc.ts` formats and parses canonical UTC timestamps using exact integer Unix
milliseconds, including dates before 1970 and after 2038. It uses Gregorian
arithmetic, with no timezone, UI or platform library. Invalid text returns `NaN`;
invalid milliseconds return an empty string. `json/patch.ts` implements RFC 7396
null removal and array replacement separately from local document merging.

`time/rfc3339.ts` parses four-digit Gregorian dates, UTC offsets and fractional
seconds, truncating to integer milliseconds. Invalid text returns `NaN`.

`crypto/hkdf.ts` implements RFC 5869 extract and expand over HMAC-SHA-256,
accepting output lengths 0–8160 bytes and returning a fresh array. Mesh uses it
for the released master-seed labels without binding a host service.

`crypto/sha256.ts` keeps the UTF-8 string-to-hex API and exposes a byte digest.
The remaining crypto modules consume byte arrays and return fresh arrays or
`undefined` for invalid inputs. `chacha20-poly1305.ts` implements the RFC 8439
IETF construction with a 32-byte key, 12-byte nonce and appended 16-byte tag.
Opening verifies the whole tag before constructing plaintext. The caller must
supply a unique nonce for each message under a key; randomness, key storage,
authentication and network access are outside these modules. No host library or
core instruction is added. The runtimes do not guarantee constant-time execution
or secure erasure of these arrays.

`text/utf8.ts` encodes lone UTF-16 surrogates as the replacement character and
strictly rejects malformed UTF-8 while decoding. `bytes/hex.ts` emits lowercase
hex and accepts either case, rejecting odd lengths and non-hexadecimal text.
Both codecs combine bounded chunks through `text/concat.ts`, which preserves its
input array and avoids repeatedly copying the entire accumulated output.

`charts/bars.tsx` accepts an optional scale maximum and per-bar colors.
`charts/geometry.ts` can spread samples within each day and generate a line
through daily integer averages. These additions share the existing SVG renderer.
`time/duration.ts` formats whole-second durations as minutes/seconds or
hours/minutes. `text/format.ts` fills up to two `%d` placeholders in catalog text.

`rpc/reply.ts` parses service envelopes without opening a transport or selecting a
provider. Missing replies stay unavailable and malformed replies fail. Applications
validate their own data and preserve their endpoint names and wire ordering.

`app/protocol.ts` dispatches typed lifecycle messages without importing a UI host,
storage or a transport. Identification returns identity metadata, minimum API 1
and protocol `0x41505031` without invoking the application callbacks. Applications
own their save, navigation and frame behavior. An absent reply differs from an
empty command reply. See Habits' `host/protocol.ts` for its use in an embedded app.

These modules are generic building blocks available to any application.
Application repositories under `Projects/<owner>/<app>` own product behavior and releases.
