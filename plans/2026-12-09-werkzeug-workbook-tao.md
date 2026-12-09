# Werkzeug and Workbook on Tao

Owner, 2026-12-09:

- "big bug in workbook it is ronuding the forumlas not jsut display that is
  incorerct the acutal fromula inptu filed umst alwasy show the corlerct full
  rela vaule not teh redacted formated verison"
- "since workbook and werkzeug are all crucial apps that we must acutaly fulyl
  migaret to tao our new ziran verison so we cannot jsut erplace it wtih c
  acutalyl need to implment fulyl in our new tao ziran and imlpmnet any moudles
  we are mising fulyl in our new system"
- "thta includes all our werkzeug apsp taht we have"

## Goal

Every Werkzeug tool and the Werkzeug host run as Tao TypeScript/TSX apps with
full legacy behavior, built by `tao/ziran`, with no legacy Ziran compiler,
Kryon, zi2c output or hand-converted C app code. Missing capabilities become
proper `tao/modules/<name>` modules (C natives only for system bindings and
portable cores, per `tao/AGENTS.md`).

Behavior references (read-only):

| Tool | Legacy folder | Tao folder |
| --- | --- | --- |
| Workbook (+ `cell`, `geld`) | `legacy/kryonlabs/workbook` | `tao/apps/waozi/workbook` |
| Werkzeug host | `legacy/waozixyz/apps/werk/src` | `tao/apps/waozi/werkzeug` |
| Pass, Calculator, Clock, Calendar, Gallery | `legacy/waozixyz/apps/werk/apps/*` | `tao/apps/waozi/werkzeug/apps/*` |
| Auth | `legacy/waozixyz/modules/auth` | `tao/apps/waozi/auth` |
| Task Manager | `legacy/kryonlabs/taskmgr` | `tao/apps/waozi/taskmgr` |
| Entity (profile) | already `tao/apps/waozi/entity` | reuse |

## Workbook formula bar bug (root cause)

Legacy fills the formula bar from Gnumeric's `gnm_cell_get_entered_text`, which
formats literal numbers with the cell's number format (`0.123456` in a `0.00`
cell shows `0.12`; committing writes the rounded value back). The edit buffer
is also a fixed 256 bytes, truncating long formulas. The Tao editor must use
the full value: Gnumeric's `gnm_cell_get_text_for_editing` semantics (general
full-precision number, percent as value×100 with `%`, dates with time when
present) and unbounded edit text.

The installed legacy `workbook`/`geld` carries an interim fix until the Tao app
replaces it (`legacy/kryonlabs/workbook` 9fe6aa5: `gnm_cell_get_text_for_editing`,
8 KiB edit buffers, no write-back of a truncated cell).

## Lanes

Workbook app, then engine: `glm-tao-workbook-tao-app`. Werkzeug host, tools,
Auth, Task Manager: `codex-tao-werkzeug-tao`.

## Workbook app lane notes (glm-tao-workbook-tao-app)

- Queue confirmed with the coordinator: Workbook app first, then the Workbook
  portable engine as a separate commit. The Werkzeug port items grouped here by
  mistake were dropped and belong to their own lane.
- `tao/modules/gnumeric` (own repo, pinned submodule) binds libspreadsheet with
  pkg-config (`libspreadsheet-1.12`), no dlopen. On hosts where the required
  `libgsf-1`/`libgoffice-0.10`/`librsvg-2.0`/`libxslt` development metadata is
  missing from the system, a support prefix such as `~/Tools/libgnumeric-dev`
  (extracted .deb headers with prefix-rewritten .pc files) supplies them via
  `PKG_CONFIG_PATH`. dlopen stays only as the documented fallback for hosts
  without pkg-config.
- The module exposes the calls legacy `gnumeric.zi` used through one `Workbook`
  userdata class: open/create, sheet metadata, `cellText` (editing text with
  `gnm_cell_get_text_for_editing` semantics — the formula bar fix),
  `cellDisplay` (grid text with the General-number grid rule), `setCell`,
  evaluate/evaluateChanged, row/column visibility and metrics, styles and
  ranges, merges, clipboard ranges, lazy undo snapshots, tab colors, chart
  bounds and RGBA rendering, and .gnumeric/.ods/.csv writers. The formula
  helpers (`formulaFindRef`, `formulaRelocate`, sheet prefixes) stay in the
  app as pure text parsing over `cellText`, since they need no library state.

- Done and pushed: `ziran/gnumeric` 00e40bf, pinned in tao 6fd6fff with the
  `native()` core declaration. Verified on a copy of Geld_Portfolio.ods
  (never the original): open 49 sheets/83505 cells, save/reload round trip
  with 0 text, display or dimension mismatches across 141297 compared cells,
  full-precision `cellText` (0.0599 shown as 0.06 keeps full value on
  commit), insert/delete rows, hide rows, style and format ranges, merges,
  tab colors, chart bounds and PNG render, copy/paste ranges, snapshot
  restore, atomic .ods/.gnumeric/.csv saves. libspreadsheet 1.12 quirk kept:
  row/col shifts and `clipboard_paste_region` report success as FALSE; the
  module maps them to plain success booleans (the legacy code was right).
- For Co-2's native SDK validation: export
  PKG_CONFIG_PATH=$HOME/Tools/libgnumeric-dev/usr/lib/x86_64-linux-gnu/pkgconfig:$HOME/Tools/libgnumeric-dev/usr/lib/pkgconfig:$PKG_CONFIG_PATH
  (prefix-rewritten .pc files from the libgnumeric-dev debs). Two dev-prefix
  symlinks were broken and now point at the system runtime libraries:
  usr/lib/x86_64-linux-gnu/librsvg-2.so -> /usr/lib/x86_64-linux-gnu/librsvg-2.so.2
  and libgsf-1.so -> /usr/lib/x86_64-linux-gnu/libgsf-1.so.114. Module link
  order needs the goffice dependency chain after -lspreadsheet (the
  native.json packages list has it).
- Engine API agreed with the workbook engine lane: the portable engine
  implements the same TypeScript surface (the module's `workbook.ts` types) for
  new workbooks and CSV, so the editor only swaps implementations.
- Missing capabilities land as their own module repos, pinned submodules:
  `modules/process` (argv/env, fork/execv/waitpid polling for the off-thread
  ODS writer child), `modules/clipboard` (platform clipboard set/read/has).
  Core grows only the minimal generic hook for file drops: Xdnd in the X11
  platform plus a `droppedFiles()` builtin that returns and clears the queue.
- App milestone pushed: `ziran/workbook` a1e8c35 adds the document host,
  editor views (toolbar, formula bar, virtual grid, chunked layers),
  `cell.tsx` CLI, geld profile/rate refresh and workbook.css; `ziran/gnumeric`
  6e17631 releases workbook resources without freeing the live wrapper;
  `ziran/process` cce6550 splits spawned argv on NUL separators. Follow-ups
  `ziran/workbook` 9814819 (frame-time drops, geld refresh signal, formula-bar
  Ctrl+S) and aa689cb (README) are pushed and pinned in tao 8266294.
- Verified on private Xvfb :421 with the clean rebuilt binary: the D15 formula
  bar shows the full real value 0.0599 while the grid displays the formatted
  0.06 (owner's bug fixed, seen in screenshots of the name box, formula input
  and grid cell); typing 0.123456789 into H52 keeps editing through the
  formula-input focus switch and the Ctrl+S save stores
  `office:value="0.123456789"` with the `$0.12` display text; Ctrl+S works
  from the grid and the formula input (keysym letters map to names under
  Ctrl in `src/zx/events.c`, the formula input handles Ctrl+S itself);
  Xdnd drop-open of a second document works through `droppedFiles()`; the
  `cell` CLI evaluates and exports the Geld copy (49 sheets); the geld
  profile's one-shot startup refresh applied live coingecko, open.er-api,
  frankfurter and Yahoo pension rates and saved with parity (differences vs
  the pristine copy are libspreadsheet-1.12 recomputation normalization plus
  the refreshed rate cells). Lane tests only ever opened /tmp copies; the
  pristine snapshot with md5 23f7583e2ab6fd960239f7c03d23fc1b is preserved at
  /tmp/workbook-smoke/geld-pristine.ods. The live original was saved at
  17:30 by the owner's desktop geld instance (rate-refresh save shape), not
  by this lane.
- Installed 2026-12-09 from the current tree: `~/.local/bin/workbook` and
  `~/.local/bin/cell` (Tao builds replacing the legacy install) and
  `~/.local/bin/geld` (existing symlink, argv0 selects the geld profile);
  desktop entries kept. The installed `geld` opened the scratch Geld copy
  with the formula bar fix visible.

- [x] Workbook app: Gnumeric module, editor, grid, menus, sheet tabs, toolbar,
  clipboard, undo, autosave, geld profile and rate refresh, `cell` CLI, install
  as `workbook`/`geld` replacing the legacy install. Formula bar fix.
- [ ] Workbook engine: the portable engine for new workbooks, CSV and hosts
  without Gnumeric (Android, web), with xml/gzip as modules; parity against the
  legacy `cell` build on the legacy fixtures.
- [ ] Werkzeug host: home dashboard, tool hosting as separate ZX images,
  account, sync, device link, records, profile via Entity, Android
  (`xyz.waozi.pass`) and web hosts, per-tool desktop entries.
  - Werkzeug is pinned as its own repo. The v1 dashboard and create-only Pass
    migration run with the private storage module. Linux and Chromium fixtures
    checked legacy file compatibility, scoped isolation, and layout persistence.
    The Home view is verified in private Xvfb and Chromium.
    An x86_64 private Android emulator verified package `xyz.waozi.pass`,
    original preference migration, file precedence, UTF-8, theme, and modes.
    Commits `9e13e3c` and `e4311be` contain the structured service hook and
    Android migration respectively. Tao `863f483` pins the embedded ZX provider.
    Private Linux and Chromium fixtures verified separate state, broker routing,
    scoped CSS, static assets, input events and close.
    Tao `3b430d6` pins Home navigation and the Entity Profile screen. A Chromium
    fixture verified tool Back messages and durable per-tool storage. An Android
    fixture verified the application ID, Werkzeug label and icon, target SDK 36,
    unsigned output and rejection of a different signing certificate. The original
    release keystore has yet to be exercised.
  - A private Linux build verified the same Workspace navigation, Entity Profile,
    tool Back handling and separated durable storage, with 0600 files in 0700
    folders. The legacy records table and sealed envelope were verified against
    synthetic records, including stale writes, data corruption and exact bytes.
    `ziran/device-secret` `2f57606` supplies the legacy local key and device
    credential formats. Verified key creation, missing lookup and reopening
    with a private Linux Secret Service. A current x86_64 Android fixture
    installed on a private emulator and verified the wrapped local key.
    Device-credential save and unlock, account sync and device linking remain open.
  - Separate ZX hosting needs a generic runtime bridge. The planned shared
    core surface is a binary image resource and a host binding for mounted child
    views. The provider owns child runtime creation, scoped services, and
    resource/event routing. Binary resource imports touch `src/compiler/modules.c`,
    `src/compiler/lower.c` and `types/ziran-core.d.ts`. The Android emulator
    fixture adds the x86_64 compiler choice in `android/build.sh` and
    `android/packages.sh`, preserving the default ARM architectures. The
    structured host binding reserves ZX opcode 64 and extends the shared
    service provider registry, compiler and browser host. Existing string RPC
    remains on opcode 30.
- [ ] Werkzeug tools: Pass, Calculator, Clock, Calendar, Gallery.
  - Pass's PBKDF2-HMAC-SHA256 capability was verified on Linux and Chromium using
    independent fixtures with empty and binary inputs, cancellation and job
    consumption. The arm64 Android fixture cross-built against libcrypto.
    The Tao generator also matched the original password and fingerprint vectors
    on Linux and Chromium, including exclusions, Unicode and hexadecimal counters.
    Additional fixtures covered the largest unsigned 64-bit counter and a UTF-8
    character split by the legacy salt limit.
  - Timed clipboard ownership is implemented in `modules/clipboard` `ca7fc26`,
    preserving the Workbook clipboard interface. Private Xvfb verified UTF-8
    text, expiry, and preserving clipboard contents set by another application.
    Chromium verified Pass copy and expiry with clipboard permissions granted.
  - Werkzeug `8c3fb4e` ports Calculator arithmetic, Clock stopwatch persistence,
    and the Calendar event model. Tao ran legacy fixtures for all three models,
    including exact Calendar JSON, recurrence and sorting, and a running legacy
    stopwatch file. Hosted UI verification is in progress.
- [ ] Auth and Task Manager.
  - Auth's TypeScript model runs in Tao. The RFC 6238 fixture passed all 18
    TOTP vectors, and an independent comparison passed 288 HMAC cases. The
    import fixture verified plain otpauth link exports, Google Authenticator
    migration protobufs, Aegis JSON, legacy record IDs, and copy history.
    The crypto implementation is pushed as `fbd4f40`. Auth's first local
    commit is `37c86ac`; Gitea organization provisioning remains open.
