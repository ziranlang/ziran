# Data format standards

## Format behavior versus API compatibility

The overview separates **Data format conformance**, **Web engines** and
**Document API compatibility**. Marked's expected HTML still comes from the
pinned Marked package, including its differences from CommonMark. Neither its
API counts nor its measurement time become format scores. JSON and XML retain
their existing grammar inventories and saved measurements.

`formats.py` supplies independent fixtures and inventories:

- CommonMark: all 652 official 0.31.2 examples in
  `../marked/commonmark.json`, compared with the original specification HTML.
- GFM: all 677 examples in the published **0.29-gfm (2019-04-06)** page,
  including base rules and extensions, extracted into `formats/gfm.json`.
  The raw published page, older release source and upstream test harness are
  pinned under `formats/upstream/`; digests and licenses are in `markdown-pins.json`.
  The upstream harness passes each example's explicit extension list to its
  converter. Base autolink and raw HTML examples therefore disable those
  extensions; extension examples enable them. Fixture metadata records the
  fence flags for exact matches and published section provenance for newer
  examples. No example is skipped, including upstream `disabled` task examples.
  This is the official example protocol, not a claim that all expected HTML
  describes one uniform all-extensions configuration. Separate mixed documents
  exercise the default GFM configuration against cmark-gfm. The original five
  authored fixtures remain in `formats/gfm-authored-extensions.json`.
  Exact byte comparisons retain all whitespace and void-tag differences.
  Passing the examples does not prove every prose requirement or GitHub's
  additional sanitization and post-processing.
- CSV: selected [RFC 4180 section 2](https://www.rfc-editor.org/rfc/rfc4180.html#section-2)
  constraints against explicit `parseRfc4180` / `formatRfc4180` entrypoints.
  Python's CSV parser independently supplies expected fields for valid inputs.
  Invalid syntax and expected wire bytes come from the RFC, because Python
  accepts bare quotes and non-CRLF line endings. This literal ABNF profile
  checks ASCII TEXTDATA, CRLF records, equal field counts and doubled quotes.
  The API treats empty input as no records and quotes a single empty field,
  preserving its distinction from no records on a parse/write round trip.
  MIME parameters, header semantics, charset negotiation and RFC 7111 fragments
  remain outside this selected inventory. RFC 4180 is Informational.
- TSV dialect: six independent fixtures for existing `parse` / `format` calls
  with a tab delimiter, doubled quotes and LF output. RFC 4180 does not define
  TSV. No universal TSV conformance is claimed.
- Workbook: seven selected native libspreadsheet paths in
  `formats/workbook.json`. `modules/gnumeric/gnumeric.c` explicitly imports
  CSV, ODS, XLSX and Gnumeric XML; `book_save` writes CSV, ODS and Gnumeric XML.
  It does not select an XLSX writer. `document.c`'s injected CSV service does
  not demonstrate portable ODS/XLSX archive support. Each row remains
  **Untested** until independent file-content probes execute it. Installed
  apps and upstream format lists earn no credit.

Run via `desktop_run(project=ziran)` under the shared build lock:

```sh
flock /tmp/zx04-perf.aI5Mzl3l/bench.lock npm run coverage:formats -- --output /tmp/ziran-formats.json
```

The registry includes `coverage:commonmark`, `coverage:gfm`, `coverage:csv`,
`coverage:tsv` and `coverage:workbook`. `coverage:formats` runs all five serially,
including the native workbook probe. Add `--inventory-only` to enumerate these
selected scopes without behavior measurements. Native workbook runs accept
`--support-prefix` when needed. Standalone reports can update the saved site:

```sh
flock /tmp/zx04-perf.aI5Mzl3l/bench.lock python3 tests/coverage/standards/formats.py --suites csv tsv commonmark gfm --output /tmp/ziran-format-site.json --site
flock /tmp/zx04-perf.aI5Mzl3l/bench.lock python3 scripts/site_coverage.py render
```

The standalone runner accepts `--suites csv tsv` for a focused run;
`--inventory-only` creates explicitly
untested reports without running a parser. The runner serially builds the
current compiler and interpreter, copies them to scratch, records their
SHA-256 hashes, and checks source/fixture hashes before and after execution.
Compiler errors or missing observations are runner errors, never passes.
Completed comparisons may contain failing cases. TypeScript callers compile the shared C99 bodies into ZX. Add
`--markdown-backends` to execute every Markdown example on native, portable
JavaScript and headless Chromium as well as the C ZX interpreter. This flag
does not extend measurements of non-Markdown suites.
Selected inventories do not enumerate every requirement of a format standard.
Its default runs the four portable format suites. Workbook selection requires
`--inventory-only`; actual native measurements use `workbook.py` below.
Source entries identify the canonical fixture digest separately from the
specification link; that digest is not a downloaded specification hash.

`workbook.py` separately compiles a C host consumer against the current
`gnumeric` provider and ZX runtime, invoking public registered native methods.
Authored CSV, ODS, XLSX and Gnumeric files must import the expected four cell
values. Saves to CSV, ODS and Gnumeric XML are decoded independently using
Python CSV, ZIP and XML readers, including Gnumeric's gzip envelope. This is
one sheet with string and number cells, commas and a literal quote. It does
not measure formulas, styles, charts, macros, archive limits or full format
specifications. No portable workbook codec or ZX image receives credit.

```sh
flock /tmp/zx04-perf.aI5Mzl3l/bench.lock python3 tests/coverage/standards/workbook.py --output /tmp/ziran-workbook.json --site
```

The installed libspreadsheet runtime and importers need their matching
development headers to build this consumer. Where `libgsf-1` and
`libgoffice-0.10` development metadata are absent, use the extracted `.deb`
support-prefix workflow documented in `modules/gnumeric/README.md`, then pass
`--support-prefix /absolute/path/to/prefix`. This changes header/library search
paths for the same native provider; it never substitutes another importer.
The native probe hash, provider/runtime source hashes, exact generated input
file hashes and dependency versions are retained in the saved measurement.

## JSON and XML

JSON and XML have their own versioned inventories, independent of language or
library exports. Refresh them with:

```sh
python3 tests/coverage/standards/refresh.py json
python3 tests/coverage/standards/refresh.py xml
```

Refresh verifies the exact public specification digest before extracting every
named grammar production. Unsupported productions remain in the denominator.
JSON measures the 30 RFC 8259 ABNF rules. XML measures the 85 numbered grammar
productions in XML 1.0 Fifth Edition, including its six compatibility productions.
The inventories describe grammar scope; they do not measure every prose
requirement, transport encoding, schema language, or an implementation's ABI.

Cases must identify their production and compare observed parsing or generation
with an independent reference. A frontend import or successful build alone does
not pass a production. Missing comparisons stay Untested. Reports identify each
frontend and runner actually exercised.

Run the behavior comparisons with:

```sh
npm run coverage:json -- --output /tmp/ziran-json.json
npm run coverage:xml -- --output /tmp/ziran-xml.json
```

JSON compares 54 accepted and rejected inputs with Node's JSON parser and
generator. C, Java, TypeScript, JavaScript, Lua and Python call the same portable
C99 parser API. Every case must agree on ZX, portable execution and native code.
Lua uses its production native provider and C/Wasm web bridge. The report freezes
the compiler, runtime, providers, headers, web artifacts and reference outputs.

XML compares documents with Chromium’s DOMParser and uses Expat for DTD
syntax, entity replacement and standalone external subsets and parsed entities.
All six callers use the native DOM host. Documents compare acceptance, root
name, namespace, text and the fixture attributes `a` and `b`. The host accepts
`application/xml-dtd` and `application/xml-external-parsed-entity` inputs in
memory. Those cases compare acceptance and rejection, including malformed
conditional sections and text declarations. They do not load external URLs or
measure DTD validity, schemas or other execution targets. The six historical
character productions use representative XML names.
