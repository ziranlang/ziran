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
  Explicit header and charset checks cover UTF-8 and US-ASCII. RFC 7111
  fragments remain outside the inventory. RFC 4180 is Informational.
- TSV: nine file checks plus seven grammar and media type checks against the
  [IANA text/tab-separated-values](https://www.iana.org/assignments/media-types/text/tab-separated-values)
  checks through explicit `parseTsv` / `formatTsv` operations. Quotes remain
  literal; the separate generic quoted dialect receives no conformance credit.
  Original dialect fixtures remain separately saved.

- Gnumeric XML, ODS and XLSX use independently authored documents in
  `formats/spreadsheets/`. The [format profiles](FORMAT_SCOPE.md) identify
  schema revisions, selected clauses, separate directions and exclusions.
  The TypeScript client runs on ZX with the Linux Gnumeric document service.
  This requires libspreadsheet 1.12.57, the OpenOffice and Excel plugins and
  the native development packages listed in `modules/gnumeric/native.json`.
  The CSV and TSV profiles still exercise the shared CSV module directly.

Verify official source hashes, OpenDocument section links and all spreadsheet
input parts with Python and `lxml`. The command caches the original publications
outside the checkout. Omit `--download` to verify a populated cache offline.

```sh
python3 tests/coverage/standards/verify_office.py /tmp/ziran-format-specs --download
```

After deliberately updating a fixture, review the independent expected values
and use `--record` to renew its digest after schema validation. Each measurement
checks the authored parts against these digests without requiring the network.

Run via `desktop_run(project=ziran)`. To refresh the document reports, run
these commands in order. The site generator validates saved feature IDs,
backend evidence, results and source hashes before writing the pages.

```sh
npm run coverage:documents -- --output "$TMPDIR/document-coverage.json"
python3 website/scripts/site_reports.py documents --report "$TMPDIR/document-coverage.json"
```

`--require-complete` additionally requires every pinned feature to pass. Use
`--inventory-only` to list the checked-in inventories without invoking readers.
For the broader formats group, including compression and Gnumeric, run

```sh
npm run coverage:formats -- --output /tmp/ziran-formats.json
```

The registry includes `coverage:commonmark`, `coverage:gfm`, `coverage:csv`,
`coverage:tsv`, `coverage:gnumeric`, `coverage:ods` and `coverage:xlsx`.
`coverage:formats` runs these suites and the document readers serially. Add
`--inventory-only` to enumerate the selected scopes without behavior measurements.
Standalone reports can update the saved site:

```sh
python3 tests/coverage/standards/formats.py --suites csv tsv gnumeric ods xlsx --output /tmp/ziran-format-site.json --site
python3 website/scripts/site_reports.py render
```

The standalone runner accepts `--suites csv tsv` for a focused run;
`--inventory-only` creates explicitly
untested reports without running a parser. The runner serially builds the
current compiler and interpreter, copies them to scratch, records their
SHA-256 hashes, and checks source/fixture hashes before and after execution.
Compiler errors or missing observations are runner errors, never passes.
Completed comparisons can contain failing cases. The Markdown and delimited
text callers compile shared C99 bodies into ZX. Add
`--markdown-backends` to execute every Markdown example on native, portable
JavaScript and headless Chromium as well as the C ZX interpreter. This flag
does not extend measurements of non-Markdown suites.
Selected inventories do not enumerate every requirement of a format standard.
Each of the five tabular profiles records the hashes of the referenced publications
separately from the digest of the selected fixture inventory.

[Workbook application regressions](../../workbook/README.md) run separately.
They do not contribute to these inventories.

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

## Compression

Run `npm run coverage:compression -- --require-complete` on Linux with a C99
compiler, Python zlib and `liblz4.so.1`. This builds only `codecs.c` and
`deflate.c` in a temporary shared library. Each encoder row requires the default setting and levels 0 through 9 to decode
byte-for-byte independently. Cases include seeded binary data, short strings,
UTF-8, mixed runs, window and block boundaries, flushes and output limits.
Each card counts behavioral groups. A group fails if any codec call fails.
The report records the number of individual codec calls separately. LZ4 also tests
65,535 and 65,536 bytes across the compact match table boundary. Decoder rows
use independent streams or explicit wire vectors. The LZ4 size prefix belongs
to the API. Offset zero is invalid by specification even if liblz4 accepts it.
The report records library versions, source hashes and the compiled artifact hash.

The denominator is the selected wire checks in `compression.py`. The 100% gate
applies to those checks only. It does not certify every RFC clause, ZIP archive
containers, LZ4 frames, language bindings or other targets. Regenerate the
inventory and verify all four publication hashes from the repository root with

```sh
(cd tests/coverage/standards && python3 -c "import refresh_formats; refresh_formats.refresh('compression')")
python3 tests/coverage/standards/formats.py --suites compression --inventory-only --output "$TMPDIR/compression-inventory.json"
```

Inventory-only runs leave every row untested. For a saved measurement replace
`--inventory-only` with `--site` and run the usual coverage site renderer.
