# Shared SDK libraries in six ZX frontends

This complements [python-libs](../python-libs/README.md). `generate.py` reads every top-level SDK `zx-package.json` library entry and excludes the library sources in the Python compatibility inventory. It records all remaining entries, including those without examples. [MATRIX.md](MATRIX.md) distinguishes asserted behavior, failed runs and unexercised entries. These are local Linux checks, not CI results or a claim about every public API member.

Each generated directory under `entries/` contains Python, TypeScript, JavaScript, Lua, C99 and Java programs. Its header and PASS marker identify the package entry and actual SDK source. The `specs_*.py` operation lists are the source of the assertions. They cover real transformations, state changes, crypto vectors, signatures/key agreement, ZIP inflate/CRC reads, model inspection, private namespace file operations and raster drawing. Fixtures are public vectors or valid input documents; no provider replies replace actual implementations.

PBKDF2 and Argon2 examples check actual job creation, cancellation, retired IDs and invalid requests; completed derivation outputs are unexercised. The device-secret example requests provider kind only. Other per-entry assertions describe their tested scope in `verification.json`.

Java executes every operation and assertion itself through named `Library` exports. `binding.c` only reexports selected SDK values and generic record/undefined helpers. It contains no example dispatcher. Python uses the same selected named exports; its dictionary literals become SDK records through the generic `_record` constructor. The original Python-compatible import examples remain in `python-libs`. TS optional and union values use dynamic annotations at the assertion boundary. Actual results must still satisfy every assertion. Other frontends import the SDK entry directly.

Run a single example from the checkout:

```sh
./ziran run examples/module-libraries/entries/math_math/main.py
./ziran run examples/module-libraries/entries/math_math/Main.java
```

Regenerate and verify through this checkout's same ZX runner:

```sh
python3 examples/module-libraries/generate.py
npm run format -- examples/module-libraries
python3 examples/module-libraries/verify.py --output /tmp/zx-shared-library-results
python3 examples/module-libraries/report.py /tmp/zx-shared-library-results/results.json
npm run format:check -- examples/module-libraries
```

`--spec core`, `--spec extended`, `--spec crypto` or `--spec adapters` selects a group. `--module package/entry` and `--language python` select smaller runs. Store evidence outside the checkout. The verifier runs one linking/execution lane, uses private Xvfb and gives each frontend its own application configuration, data and namespace root. File examples receive `ZX_EXAMPLE_ROOT` pointing to a created temporary directory; set this explicitly for standalone execution. `scratch-inputs.ts` reads that environment variable through the real process API. The process environment examples receive `ZX_EXAMPLE_TOKEN='ZX environment example'` and an empty `ZX_EXAMPLE_EMPTY`; set these for standalone execution. `TMPDIR` and `XDG_CACHE_HOME` may locate temporary compiler files on a volume with adequate space; they do not change the runner or implementation. OQS uses its package's documented preparation step and real library.

`verification.json` includes source, facade, Java binding and shared value-helper hashes plus per-cell compiler/runner hashes. A timeout terminates the example's process group. Failed runs retain bounded diagnostics; full logs stay in the evidence directory. `report.py` rejects incomplete evidence or changed inputs. It never upgrades an unexercised entry to a pass.

For a milestone containing selected groups, repeat `report.py --spec GROUP` for every included group. The report records that selection and still lists every other manifest entry as unexercised.

## Refresh one entry in the full matrix

After regenerating and formatting the clients, run all six languages for the
changed entry. Start from the current full report and exclude the entry being
replaced. This lets `report.py` detect a missing result even if an earlier run
passed. Run these commands from the SDK root.

```sh
entry=http/text
suite=examples/module-libraries
out=$(mktemp -d /tmp/zx-entry.XXXXXXXX)
python3 "$suite/verify.py" --module "$entry" --output "$out"
python3 - "$entry" <<'PYTHON' > "$out/unchanged.json"
import json, sys
with open('examples/module-libraries/verification.json') as source:
    rows = json.load(source)['modules']
json.dump([row for row in rows if row['module'] != sys.argv[1]], sys.stdout)
PYTHON
python3 "$suite/report.py" "$out/unchanged.json" "$out/results.json"
git diff -- "$suite/verification.json" "$suite/inventory.json" "$suite/MATRIX.md"
```

Check the six new results and their limitations. Keep failures visible. If a
shared dependency changed, rerun every affected entry even when its client
source stayed the same. Use the full run above when the scope is unclear.
Commit the evidence with the corresponding module pin, specs and clients.

## What the examples cover

The `design` group checks color/palette calculations, spacing, progress normalization, virtual-list windows, packaged icon lookup and SVG element geometry/attributes. These element assertions do not claim rendered interaction coverage. The `media` group decodes the checked-in real QR PNG and exercises the paint engine's flood fill, undo and document round trip. `fixtures/generate_qr.py` records the fixture's generation method; QR decoding runs in ZX, without that Python dependency. Fixture bytes are included in verification hashes. The `documents` group creates and edits a real Gnumeric workbook.

The `services` group includes asynchronous document writes. Generated frontend helpers poll the actual write's `done`, `failed` and `conflict` methods for at most 500 iterations, sleeping 10 ms through the real process provider between polls. Each example separately asserts the required terminal outcome and durable read. Java declares the write interface and performs this loop itself.

Native Gnumeric verification needs the installed Gnumeric library and development metadata for its declared dependency chain, including `libgsf-1-dev`, `libgoffice-0.10-dev`, `librsvg2-dev` and `libxslt1-dev`. A `PKG_CONFIG_PATH` pointing at matching Debian development packages supplies that metadata when it is outside the standard search path; the examples still call the installed Gnumeric implementation.

The `elements` group inspects real SVG attribute normalization and Markdown/Material node construction. The `place` example runs with `TZ=Europe/London` and reads the real host zone table; its expected coordinates come from the `+513030-0000731` row. The `host_files` group reads a checked-in UTF-8 app asset and prior-version UTF-8/Latin-1 files created under the verifier's isolated data directory. Run those migration checks through the verifier to prepare the fixture.

The `gestures` group exercises popover dismissal, live tooltip content, press/hold timing and drag start/move/release transitions. `state.c` supplies generic mutable cells with read, write and close callbacks. The frontend programs call the actual SDK gesture functions and assert their state changes themselves; the helper contains no SDK scenario.

The `local_ui` group checks counter persistence, dynamic text measurement bindings, editor undo/redo, picker opening/dismissal and clipboard writes. Entries listed in its `HOSTED` set run through `host-python.ts`, `host-java.ts`, etc. Each wrapper imports that frontend's program; `ui-host.tsx` opens the real ZX window and invokes the program in its first frame. Every SDK operation and assertion remains in the frontend source. For example, run `xvfb-run -a ./ziran run examples/module-libraries/entries/clipboard_clipboard/host-java.ts`. The verifier clears inherited desktop variables before creating its private display. Evidence records both the frontend source and host entry, including their hashes. Text measurement examples assert live binding construction; rendered glyph measurements remain unexercised.

The final `then_equal(promise, expected)` operation asserts fulfillment inside a continuation written in each frontend. It prints the sole PASS marker after the result matches, while the ZX runner drains real jobs and timers after `main` returns. Java declares its continuation interface and callback in Java. Lua and Java use the generic `async-values.c` binding, which preserves the receiver for the actual Promise `then` method; the Lua callback performs the assertion. A missing or rejected continuation cannot produce a pass.

The `host_media` group decodes a generated nonzero 440 Hz WAV, loads and releases it, binds real string/value host services, and opens a child ZX image built from `embedded-guest.tsx` in the current tree. Embedded assertions cover identity, isolated state, a real broker callback, duplicate identity rejection and closure. The verifier records the compiled child image hash. `host-inputs.ts` declares actual providers and supplies resources; it contains no demonstration dispatcher.

The `runtime_ui` group awaits two real WASM-4 frames, checks the observed frame count and seven framebuffer pixels in each frontend, and closes through the C99 provider. Its GDX audio checks exercise real voice/music state at zero gain. The CUI draw callback uses a native closure in each frontend, including a Java callback with named SDK calls. Scroll assertions compare real descendant bounds before scrolling and after restoring the viewport.

The `desktop_services` group runs an isolated shell PTY, asserts its title/output/exit code and round-trips configuration and session state. It reads actual desktop volumes and a directory icon, releases the icon, and checks private-window tray visibility. Tray publication and menu activation remain unexercised without a private StatusNotifier watcher. The verifier isolates `XDG_DATA_HOME`, `XDG_CONFIG_HOME` and `XDG_STATE_HOME`; its private X server uses local text input via `XMODIFIERS=@im=none`.

The `capture_state` examples make non-capturing status queries only. They never call `record()` or `camera.open()`. Linux camera poll/close assertions describe normalization of the unavailable provider; they do not establish camera-frame support. Per-entry limitations, including validation-only and unavailable physical operations, are retained in `inventory.json` and every frontend's `verification.json` row.

WebSocket examples use a bounded, real loopback peer on an ephemeral port. `websocket-peer.py` validates the HTTP upgrade and masked frames, echoes text and binary data, and shuts down and joins its thread after each example. No external server or persistent service is used.

For a focused replacement when unrelated modules have changed since the last full run, use `report.py --module app/links RESULTS.json`. It validates all six replacement cells and their hashes, retains the other historical rows unchanged, and records separate update and full-matrix dates. A retained row is not a current-tree rerun.

New examples without recorded runs remain U in a focused update and appear in `pending_evidence`. They do not prevent an independently verified entry from being recorded. A full report still requires every generated entry in all six frontends.
