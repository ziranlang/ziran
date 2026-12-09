# Practice

`sessions.ts` reads Practice records from Breeze's `private.inbe.v1.sessions`
collection. It preserves activity IDs, the default activity order, local dates,
measured rounds, mood and session details. Older sessions with no measured
details remain readable. Replacing rounds updates Breeze's round hash and keeps
the original fields, including fields this port does not interpret.

Source behavior comes from `src/storage/sync_record_codec.zi`,
`src/storage/storage_sessions.zi`, `src/storage/storage_session_details.zi`
and `src/apps/habits_service_host.zi` in the [Breeze repository](https://git.waozi.xyz/waozi/breeze).

## Independent app

Practice runs as its own installed application (`ziran.toml`: id `practice`,
api 1, `ui = true`, capability `xyz.waozi.habits.links` 1). `app.tsx` opens the
window, exports the default view and publishes `PracticeService`, the installed
link service entrypoint: the `api` identity probe plus the Habits links v1
operations (describe, read, edit with `habits.v1.links.edit-result` polling) of
the currently active Entity account.

`state.ts` connects the Entity active account independently, opens the
account-scoped replica (`documents("practice")` via `account.ts`) and drives the
signed sync through Mesh `accountSync` with the `acceptsPractice` collection
filter. On Android, use the account controls in Practice to restore the same
Entity account used in Habits. Both apps must select the same preferred node.
Durable operations are preserved:
an accepted edit returns an unavailable receipt whose `poll` reports the exact
outcome of that write once its snapshot is durable, overlapping edits stay
blocked (identical retries share the handle) until `settle()` resolves the held
write, stale bases get conflicts, and lost durable races report conflicts
without destroying data. The guest view and scope mismatches stay unavailable.
The installed runtime uses `PracticeServiceFrame()` to advance a requested
read and to settle and upload accepted writes without opening the Android
window. It stops scheduling service work when those operations settle.

`android/manifest.xml` installs the ZxActivity launch entry (`singleTask`) and
the exported `com.ziran.app.InstalledServiceProvider` (authority
`org.ziranlang.installedapp.practice`, installed-api 1, and the
links contract metadata); `android/build.sh` is the stable APK invocation
(package `xyz.waozi.practice`). UI text is English by design; no locale files
are added.
