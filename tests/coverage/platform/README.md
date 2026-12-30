# Platform parity coverage

Headless runner for the SDK module and cross-platform parity suites. It
builds one portable ZX image per probe program with an injected endpoint
configuration, runs the same image on every available backend, compares the
printed `CASE` reports, and writes a measured profile for
`website/scripts/site_behavior.py`.

```sh
node tests/coverage/platform/run.ts
```

Options:

- `--output FILE` — profile destination, default `/tmp/ziran-platform.json`.
- `--targets zx,native,browser` — subset of backends to run. Results list only
  the backends that ran.
- `--android SERIAL` — also build the probe APK, install it on that device
  (serial from the Harmony device registry), pull the Files-workspace report
  with `run-as`, then force-stop and uninstall.
- `--port N` — harness HTTP/WebSocket port (default 47911); the runner stops
  the server before exiting.
- `--keep` — keep the scratch directory (printed on success) for debugging.

## Suites

- `sdk` — one row per probe case, keyed by the `CASE` id. Covers SQLite
  (tables, typed values, parameter binding, read-only imports, error and
  closed workflows), the Files workspace (private writes, offsets, removal,
  invalid names), HTTP (text, entity tags, headers, POST echo, 404,
  If-None-Match 304, binary chunks, invalid URLs), WebSocket (handshake, text
  and binary echo, closing handshake, refused connections), Audio (WAV decode,
  duration, voice control, invalid input) plus JSON, CSV, bytes, crypto and
  UTF-8 known-answer cases.
- `platform` — one row per probe program. A backend passes when its complete
  printed report, including the Files-workspace round trip, is identical to
  the reference backend.

## Programs

`programs/all.ts` runs every module probe except WebSocket;
`programs/socket.ts` runs the WebSocket probe. The split exists because the
Android build rejects the WebSocket provider outright, and the runner captures
that diagnostic with a host-side `services --target android` scan. Case
details never include backend-specific text, so identical programs must print
identical reports.

## Backend notes

- `zx` — `./ziran run IMAGE.zx` with a fresh `XDG_DATA_HOME` so the SQLite
  store and Files workspaces start empty; providers come from the scanned
  launch configuration.
- `native` — `./ziran build IMAGE --target native` from the same image, then
  the executable runs with its own fresh data directory.
- `browser` — `./ziran build IMAGE --target web`, served over loopback HTTP,
  driven by headless Chromium (`playwright-core`, override the binary with
  `CHROMIUM`). The driver clicks periodically so the audio context unlocks
  through the documented trusted-activation workflow.
- `android` — `android/build.sh` from the same image with
  `AndroidManifest.xml`, which permits cleartext HTTP to loopback only. The
  runner forwards the harness port with `adb reverse`, installs with
  `adb install -r -t`, starts the activity once and pulls the report over
  `run-as`. It then removes the port forward and uninstalls the probe.

A backend run that stops before printing `DONE` leaves its column unresolved
with the exit status. A completed run fails every case it reports as failed or
never reaches. Native WebSocket needs a libcurl built with the `ws` scheme;
`tools/native-env` skips Nix curl packages without it.
