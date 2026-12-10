# Browser storage providers in C

Design for moving the logic of `modules/storage/web.ts` and
`modules/private-storage/web.ts` into C that runs in the app's Wasm, with a
thin JavaScript adapter that only makes IndexedDB, localStorage and
BroadcastChannel calls. Implementation starts after SDK8 publishes, in the
order storage, private-storage, http, graphics.

## Shared plumbing (step 0)

Today a module's browser service is the JavaScript named by `service.json`
`"web"`, and the browser runtime routes `service("storage")` to it. Both
providers need a second form:

- `"web": {"sources": [...], "adapter": "adapter.ts"}` compiles the C sources
  into the app's Emscripten native module next to the module's natives, and
  bundles the adapter's `EM_JS`/`EM_ASYNC_JS` library functions.
- The C provider registers the service with the existing host service
  registry; the browser runtime routes the service name to it instead of a
  JavaScript provider. One registry dispatches both kinds of provider.
- Browser callbacks (request success, transaction complete or abort, channel
  messages) call exported C functions synchronously, so the C state machine
  sees every event in order, exactly as the JavaScript closures do now.

The same plumbing serves http and graphics (decision B): fetch,
AbortController, timers, the URL parser and canvas become adapter calls, and
the broker tables, limits and validation move into C next to `protocol.c`.

## Storage (`storage/web.ts`)

### C state

| Current TypeScript | C provider | Native worker (`posix.c`) |
| --- | --- | --- |
| `state: opening/ready/failed` | `Store.state`, same three values | not needed: files are always available |
| `next`, `W<n>` ids | `Store.next`, same ids | `Storage.next`, same `W<n>` ids |
| `flights` map | `Flight` table: id, key, kind, expectation, state, text | `Job` list |
| `chains` per key (plain changes) | per-key list of plain flight ids | queue order per file |
| `overlay` | key → text or removed, set on a plain change | latest unsettled plain job for the file |
| `mirror` | key → durable text, loaded once, updated on done | the file on disk |
| `settled` ring of 4096 | same ring, pruning settled flights only | same 4096-entry ring |
| `parseExpected`, `validName`, framing | C, sharing `wire.h` and `version()` | same code |
| digest of UTF-16LE units | `document_digest` under `__EMSCRIPTEN__` (already C) | UTF-8 digest |

States per flight are pending, done, failed and conflict, the same four the
native worker reports, and `status` answers them with the same reply shape.

### Events and adapter calls

1. Open: `adapter_open("ziran-documents", 1)` creates the `documents` and
   `meta` stores on upgrade. Success calls `storage_opened(handle)`, and error
   calls `storage_failed()`.
2. Migration: in one strict readwrite transaction, the adapter reads the
   `documents-v2` marker and the legacy localStorage keys and texts, and asks
   whether each candidate row exists. It then calls
   `storage_migration(marker_keys, entries)`. C applies the `LEGACY_KEY`
   pattern, `validName`, coverage and "existing row wins", and returns the
   puts and the new marker, which the adapter writes in the same
   transaction. Complete leads to load; abort leads to failed.
3. Load: `getAll` rows go to `storage_loaded(rows)`, which fills the mirror
   and sets ready.
4. Change: `accept()` stays in C. It sets the overlay and chain for plain
   changes and records the flight, then asks the adapter to start a
   transaction for it. For a compare-and-write, the adapter's `get` result
   calls `storage_compare(id, row)`, and C decides apply or conflict (and
   refreshes the mirror on a conflict) from the digest or text. Complete and
   abort call `storage_settled(id, outcome)`, which runs the current
   `settleFlight` rules: the mirror is updated on done, and the chain and
   overlay are cleared when the last plain flight settles.
5. Read: served from overlay, then mirror, synchronously, as now.
6. `discard`: answers ok, because every accepted change already owns its
   transaction, the same as the current browser provider.

### Differences from native that stay

- A browser read during an in-flight compare-and-write returns the mirror,
  the value before the change, because the browser cannot block. Native
  waits for the running commit. Both match their current behavior.
- IndexedDB orders the transactions, so the C provider keeps no worker
  queue.

## Private storage (`private-storage/web.ts`)

### C state

| Current TypeScript | C provider |
| --- | --- |
| `mounts`: name → database, failed, snapshots | `Mount` table with an adapter database handle |
| `Snapshot`: opening/ready/failed and the file map | per-directory snapshot: path → mode and byte contents |
| `writes` outcome map with a 4096 ring | same table and ring, ids from `sequence` |
| `component`, folders ≤ 16, root and predecessor rules | C validation |
| `regular`, `text` (mode mask, 1 MiB cap, fatal UTF-8) | C, using `zx_text_utf8_valid` |
| `createMissingDirectories` | C computes the directory chain; the adapter gets and puts |

### Events and adapter calls

1. Mount: `adapter_mount(name, 21)` creates `FILE_DATA` and its `timestamp`
   index on upgrade. Success calls `private_mounted(handle)`, error and
   `versionchange` call `private_mount_failed(mount)`, and C then rescans
   every waiting snapshot.
2. Snapshot scan: the adapter opens the directory's key range cursor and
   calls `private_scan_item(scan, key, mode, contents)`. C returns "continue"
   or "skip to key" (skipping subdirectories as now) and fills a pending file
   map, which `private_scan_done(scan)` publishes. Abort marks the snapshot
   failed.
3. Change: C validates the request and expectation, encodes the text and
   checks the 1 MiB cap, then starts a strict readwrite transaction through
   the adapter. The `get` result calls `private_compare(id, entry)`. C rejects
   a non-regular entry by aborting, decides conflict, or asks the adapter to
   delete, or to create the missing directories and put the file. Complete
   calls `private_settled(id, outcome, result)`, which updates the snapshot
   and asks the adapter to post the directory to the channel on done. Abort
   settles as failed.
4. Channel: a `ziran-private-storage` message calls
   `private_invalidate(mount, directory)`, which rescans that snapshot.
5. `documentPath` stays unavailable in browsers.

### Mapping to the native provider

The native private-storage provider stays synchronous. The browser provider
keeps its ticket replies (`{ok, id}` then `status`), which the shared document
client already polls, and the same pending, done, failed and conflict
outcomes as the storage worker.

## Verification

- Chromium parity against the current providers. A scripted sequence of
  service calls records every reply, through open, migration from seeded
  localStorage keys, reads, plain and compare-and-write changes, conflicts,
  removes, status polling and dispose. A second page covers the cross-tab
  migration marker and BroadcastChannel refresh. Replies must match the
  current TypeScript providers line for line.
- The Habits 116-step check in Chromium, and the Entity, Diary and Practice
  checks that use private storage.
- Timing in Chromium before and after: call overhead and time to settle per
  change, with no regression beyond measurement noise.
- ASan and UBSan on a native build of the C cores with a recorded event
  script.
- Both ARM builds still link, because the native providers are unchanged.
