# Diary

The original Diary component of Breeze stores version 1 day records. This
directory contains the record reader, writer, photo reader and day
editor. The record reader takes decrypted records for one account and returns
the days that contain authored text or a valid photo. Standalone Habits supplies
the selected account, signed Mesh transport and pending-write storage. The day
editor opens and edits the original Markdown. Preview renders formatted text
and inline photo controls. Gallery lists the selected day's account photos
and attachments. Inserting a photo places its Markdown on a line at the
editor caret and saves it through the account outbox. Photos are released
when the view closes or the active account changes.

## Attribution

Ported from the original Breeze sources, read-only:

- `src/apps/diary_records.zi` - record keys, chunking, entry parsing and
  byte validation (`DiaryRecordRead`, `DiaryMediaParse`).
- `apps/diary/src/native/diary_achievements.zi` - day qualification
  (`DiaryEntryOf`, `AchievementDiaryPhoto`, `DiaryWrittenDays`).
- `apps/diary/src/native/diary_markdown.zi` - photo embed parsing and the
  file name and library place rules (`DiaryEmbedAt`, `DiaryFileNameValid`,
  `DiaryLibraryPathValid`).
- Ziran `std/json_scan.zi` and the media library's `MediaPlaceHash` - JSON
  and place scanning rules.

Persisted identifiers, wire bytes and the day JSON format are preserved
unchanged; released versions keep reading the same records.

## Record format (v1, unchanged)

- `cell.diary.file.NAME` carries an entry. A day document
  (`YYYY-MM-DD.json`) syncs its bytes as lowercase hex chunks beside the
  entry, `cell.diary.chunk.HASH.N` (1024 bytes of payload per chunk), and
  becomes readable only when all chunks and its hash validate. Its manifest
  is `{"hash":"<64 hex>","count":<chunks>,"size":<bytes>}`.
- A media entry is `{"hash":"<64 hex>","size":<bytes>}`, optionally with
  `"blob"` and `"key"` (a sealed copy's SHA-256 and its key) or `"photo"`.
  Pre-copy photo records also used `"count"` with the same original hex chunks.
  The `.json` suffix distinguishes the day file. When an Entity photo owns the
  media hash, its availability or tombstone controls the attachment.
- A day document is `{"version":1,"date":"YYYY-MM-DD","text":"...",
  "photos":[{"file":"...","name":"..."}]}`. The text is the entry, in
  Markdown, and the only source of truth; `photos` lists the Diary files
  older versions show below the entry.

## API (`records.ts`)

```ts
export function diaryDays(
  files: Record<string, string>,
  mediaExists: (hash: string) => boolean
): number[];

export function diaryDay(
  files: Record<string, string>,
  day: number
): string | undefined;

export function diaryEntryText(document: string, day: number): string | undefined;
```

- `files` maps full record keys (`cell.diary.file.NAME`,
  `cell.diary.chunk.HASH.N`) to their decrypted values, one account's scope.
- `mediaExists(hash)` plays the original library check: it answers whether
  the account's media library holds the photo with this SHA-256 (a valid,
  untrashed item). Diary-file photos qualify from their own record entry.
- `diaryDays` answers every day with a real entry - authored text or a valid
  photo - oldest first, as civil `YYYYMMDD` numbers. Days whose document
  does not verify or does not qualify are left out; broken or missing media
  does not qualify.
- `diaryDay` answers the day's verified JSON document bytes as text, or
  `undefined` when the day is not a civil date, the record is missing or the
  chunks, size or hash do not validate. Verification is byte-level only;
  whether the document is a well-formed, qualifying entry is `diaryDays`'
  question.
- `diaryEntryText` answers the validated entry text of a day document, the
  original editor's Load path: one complete JSON value whose first version is
  1, whose first date names the day, whose `photos` value is a valid array
  with each row naming a valid Diary file and a string name, and whose `text`
  is a string. `undefined` when any check fails.

## Files

- `records.ts` - the public API, record reading and day qualification.
- `json.ts` - byte-level JSON scanning ported from `std/json_scan.zi` (the
  original's grammar, first-match members and decoded byte limits).
- `embeds.ts` - Diary embed parsing and the file name, library place and
  hash rules from `diary_markdown.zi` and `media_store.zi`.
- `changes.ts` - day modifications and content-addressed chunk generation.
- `library.ts` - account photo metadata and deletion precedence.
- `gallery.ts` - the day gallery, deduplication and caret-relative insertion.
- `attachments.ts` - download and replica plans for original photo records.
- `photo.ts` - scoped download, verification and display lifecycle.
- `preview.ts` - the paginated Markdown and photo presentation.
- `view.tsx` - the day editor used by Habits.

Checks: `tsc -p apps/waozi/diary/tsconfig.json` and
`./ziran check apps/waozi/diary/records.ts` from the Tao root.
