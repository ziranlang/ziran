# Practice

`sessions.ts` reads Practice records from Breeze's `private.inbe.v1.sessions`
collection. It preserves activity IDs, the default activity order, local dates,
measured rounds, mood and session details. Older sessions with no measured
details remain readable. Replacing rounds updates Breeze's round hash and keeps
the original fields, including fields this port does not interpret.

Source behavior comes from `src/storage/sync_record_codec.zi`,
`src/storage/storage_sessions.zi`, `src/storage/storage_session_details.zi`
and `src/apps/habits_service_host.zi` in the [Breeze repository](https://git.waozi.xyz/waozi/breeze).
