# Practice phone-lag lane report, 2026-12-17

Session `claude-ziran-phone-lag-practice-packs`. Owner items: the Practice
image size ("why are the image sizes so huge"), Moto e6 play verification of
Breeze (printing, typing, dialogs, Practice playback), and the frame-time
before/after on a scripted scroll. The insets/black-bars item moved to its own
lane mid-day; this report covers what landed here.

## Image size: the pack split (landed, pushed)

Practice embedded two narration packs, one per practice: `taichi-preview.bin`
(26,433,330 bytes, PVP4) and `salutation-voices.bin` (3,260,681 bytes, PVO1),
29,694,011 bytes of Opus audio for ten languages × two voices. The split
landing in 0ed6d21f keeps only the two default English slices in the image and
turns the rest into on-demand downloads:

- Embedded narration audio: 29,694,011 → 1,261,805 bytes (taichi-en-default
  1,057,167 + salutation-en-default 204,638) — **−28.4 MB, −95.7%**.
- All 40 slices total 29,697,051 bytes; the 38 non-default slices (28,435,246
  bytes) download on demand from
  `https://api.waozi.xyz/api/v2/packages/inbe.practices/<sha256>` into the
  durable `practice-preview` document cache.
- APK: the pre-split arm64 APK from this morning (11:42) was 53,544,109 bytes;
  the new universal APK is 35,112,206 bytes. Apples-to-apples at arm64-only
  (subtracting the 16,952,996-byte armv7 lib), roughly 18.2 MB vs 53.5 MB
  (−66%). The remaining weight is the runtime and the figure assets, not
  narration.

Mechanics, all committed in the practice repo as 0ed6d21f ("Split Practice
narration packs into per-language slices", pushed to master):

- `content/split-preview.py` regenerates `content/preview/` from the packs
  with `--from <dir with the two original bins>` (they left the tree; pull
  them from history when regenerating). Every clip extracted from a slice is
  checked byte-identical against the same clip from the original pack before
  anything is written; slice bytes are deterministic.
- `content/preview/catalog.txt`: 40 rows, schema 1, one row per practice ×
  language × voice with sha256 + size. Default-voice rows omit the voice key
  (the grants catalog contract rejects a present-but-empty product key).
- `content/preview.c`: `practice.previewVoice` unchanged for embedded slices;
  new `practice.previewBegin(size, sha256)` returns a handle object whose
  `append`/`finish`/`part`/`close` closures assemble the download in C.
  `finish()` gates on the SHA-256 the bundled table carries, so a slice only
  becomes readable after byte-exact assembly; `previewVoice` reads a whole
  handle through its `previewState` member (the pack userdata), so download
  and cache paths share one reader. `part(offset, length)` streams chunks out
  for durable writes without re-reading the whole pack.
- `content/preview-pack.ts` + `content/preview.ts`: durable marker protocol —
  a slice counts as installed only after every 32 KiB chunk and the final
  size marker are durable; a reader re-verifies the marker text and re-hashes
  the assembled bytes in C, so a corrupted cache entry can only fail, never
  answer wrong bytes.
- `downloads.tsx`/`view.tsx`/`narration.ts`: non-default voices and languages
  show a download affordance with progress; bundled rows never download.
- `preview-slices.test.tsx`: embedded en slices answer byte-goldens; the ja
  slice reads like the original through the C reader; catalog rows verified;
  download-path handles proven byte-exact by the C-side SHA-256 check, with
  `part()` bounds and cleared/failed handles refusing.

Gates, all green on the current master compiler (after the load-time lane's
verified.c app-link fix): `make check` (20:48), preview-slices PASS (re-run
green after the compiler rebuild), Practice actions PASS (five locales at
320/392/720), practice + breeze `--target native` builds exit 0, practice
universal APK 35,112,206 bytes, Breeze debug APK exit 0. Both apps type-check
clean (`ziran check app.tsx`).

Outstanding on this item: the 38 non-default slices are **not yet published**
to the package server — every URL answers 404 as of 21:10. That is the
content-release step on owner infra; until it lands, downloads fail with the
slice shown as failed, never wrong bytes.

## Moto verification (blocked on the insets-lane handover)

The Moto e6 play (ZE2223BQZT) BEFORE evidence is captured and handed to the
insets lane: screenshot at
`/mnt/storage/Projects/waozi/practice/plans/insets/before-main.png`, pixel
analysis (content correctly padded — scene starts at y=53; the defect is
scene-colored bar areas + dark icons), window dump facts, and the uncommitted
ZxActivity.java fix in the shared tree (configure-once black bars + light
icons), which that lane may keep, rework or drop. The Moto stays untouched
from this lane until the insets lane reports its fix installed. The AFTER
run — printing, typing/IME, dialogs, Practice playback + downloaded voice
pack, and the frame-time before/after against the 12-16 baseline
(93.18% janky, p50 23 / p90 32 / p95 36 ms) — runs the moment the Moto is
free.

## Pixel 4a (passive only)

Not connected at inspection time (21:0x): `adb devices` over the thinkpad
ssh bridge listed no devices. Passive check resumes when it is reattached.

## Shared-tree build recovery

The tree broke twice under other lanes' work (digest undefined references,
then the missing verified.c in the app-link source list); both were reported
to the coordinator with failure signatures, and the load-time lane fixed the
link in 7a349f769 + 07041b484. This lane's files stayed green throughout
(type checks passed during the breaks). Practice and Breeze build and launch
again: Practice launches under Xvfb (actions test), Breeze builds native and
as a debug APK; the on-device Breeze launch slot belongs to the insets lane.
