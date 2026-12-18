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

## Moto after-verification (done 12-18 03:2x–03:5x, handover build)

On the insets lane's handover build — Breeze xyz.waozi.inbe.debug 0.1.23-dev
(versionCode 31, 32-bit layout fix f4290610f + black-bar/inset fix
88779744d), Moto e6 play ZE2223BQZT:

- **Lesson playback works.** Three complete lessons on this build: two on
  the default English female voice pre-handover (0m48s, 1m07s) and "Neck
  turns and nods" (0m47s) during this verification. Cues advance, the figure
  animates, an app AAudio player sits in state:started during playback, the
  Results screen appears, and results were discarded to leave owner data
  alone.
- **Non-default voices fail cleanly, not crash.** Male voice picked in the
  customize sheet (the customize sheet also opened from the card's Customize
  button after earlier coordinate misses), then a Free tai chi lesson played
  end-to-end while the unpublished male slice 404'd: narration stays silent,
  the lesson still completes to Results. Female voice restored afterwards.
- **Printing doesn't crash.** Diary's Print settings dialog opens fully
  drawn (dates, days-per-page, layout, prefill), scrolls with the IME up
  without blanking, "Print selected pass" hands off to the system print
  preview which renders the page (1/1, Diary 2027-01-01—2027-01-31), back
  returns with the dialog's scroll position intact, Close works.
- **IME typing works.** Typed, deleted 5, retyped, then cleared 20+ chars
  in the Diary editor; composition, cursor and Gboard suggestions stayed
  consistent; test text removed afterwards.
- **Dialogs open and close.** Lessons dialog, player settings, customize
  sheet, print dialog and the system print preview all opened/closed clean.
- **Frame times: the baseline instrument no longer applies.** gfxinfo's
  frame counter registers ZERO frames on this build (the custom-GL
  SurfaceView never feeds HWUI's profiler), so the 0.1.21 baseline numbers
  (93.18% janky, p50 23 / p90 32 / p95 36 ms, 308 frames on the same swipe
  script) have no apples-to-apples successor on vc31. Measured instead at
  the display with SurfaceFlinger present timestamps: under the identical
  8-swipe script the static Practice card presents 0 frames (render-on-demand;
  the old build burned 308 frames there), and scroll bursts pace at
  p50 69 / p90 87 ms (~14 fps) with about two presents per swipe gesture.
  During lesson playback the buffer queue reports fps=1.5–3.0 with the
  figure animating. Scrolling and playback are still low-fps on this device;
  the remaining lever is the runtime render loop, not pack sizes.
- **Crash summary:** zero FATAL/AndroidRuntime lines in the full error-level
  logcat capture across the whole session (the only "FATAL" grep hits were
  my own adb command lines echoed into the log). The working build stays
  installed; Diary left clean; voice back on the default.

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
