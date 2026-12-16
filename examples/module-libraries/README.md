# Shared SDK libraries in six ZX frontends

This complements [python-libs](../python-libs/README.md). `generate.py` reads every top-level SDK `zx-package.json` library entry and excludes the 50 library sources in the Python compatibility inventory. It records all remaining entries, including those without examples. [MATRIX.md](MATRIX.md) distinguishes asserted behavior, failed runs and unexercised entries. These are local Linux checks, not CI results or a claim about every public API member.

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

`--spec core`, `--spec extended`, `--spec crypto` or `--spec adapters` selects a group. `--module package/entry` and `--language python` select smaller runs. Store evidence outside the checkout. The verifier runs one linking/execution lane, uses private Xvfb, isolates application configuration/data and gives namespace operations a fresh explicit root. The process/file fixtures use `/mnt/storage/ziran-examples-scratch`; create this scratch directory before those examples. The process environment examples receive `ZX_EXAMPLE_TOKEN='ZX environment example'` and an empty `ZX_EXAMPLE_EMPTY`; set these for standalone execution. `TMPDIR` and `XDG_CACHE_HOME` may locate temporary compiler files on a volume with adequate space; they do not change the runner or implementation. OQS uses its package's documented preparation step and real library.

`verification.json` includes source, facade, Java binding and shared value-helper hashes plus per-cell compiler/runner hashes. A timeout terminates the example's process group. Failed runs retain bounded diagnostics; full logs stay in the evidence directory. `report.py` rejects incomplete evidence or changed inputs. It never upgrades an unexercised entry to a pass.

For a milestone containing selected groups, repeat `report.py --spec GROUP` for every included group. The report records that selection and still lists every other manifest entry as unexercised.

The `design` group checks color/palette calculations, spacing, progress normalization, virtual-list windows, packaged icon lookup and SVG element geometry/attributes. These element assertions do not claim rendered interaction coverage. The `media` group decodes the checked-in real QR PNG and exercises the paint engine's flood fill, undo and document round trip. `fixtures/generate_qr.py` records the fixture's generation method; QR decoding runs in ZX, without that Python dependency. Fixture bytes are included in verification hashes. The `documents` group creates and edits a real Gnumeric workbook.

The `services` group includes asynchronous document writes. Generated frontend helpers poll the actual write's `done`, `failed` and `conflict` methods for at most 500 iterations, sleeping 10 ms through the real process provider between polls. Each example separately asserts the required terminal outcome and durable read. Java declares the write interface and performs this loop itself.

Native Gnumeric verification needs the installed Gnumeric library and development metadata for its declared dependency chain, including `libgsf-1-dev`, `libgoffice-0.10-dev`, `librsvg2-dev` and `libxslt1-dev`. A `PKG_CONFIG_PATH` pointing at matching Debian development packages supplies that metadata when it is outside the standard search path; the examples still call the installed Gnumeric implementation.

The `elements` group inspects real SVG attribute normalization and Markdown/Material node construction. The `place` example runs with `TZ=Europe/London` and reads the real host zone table; its expected coordinates come from the `+513030-0000731` row. The `host_files` group reads a checked-in UTF-8 app asset and prior-version UTF-8/Latin-1 files created under the verifier's isolated data directory. Run those migration checks through the verifier to prepare the fixture.

The `gestures` group exercises popover dismissal, live tooltip content, press/hold timing and drag start/move/release transitions. `state.c` supplies generic mutable cells with read, write and close callbacks. The frontend programs call the actual SDK gesture functions and assert their state changes themselves; the helper contains no SDK scenario.
