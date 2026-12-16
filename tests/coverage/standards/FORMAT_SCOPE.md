# TSV, CSV and workbook evidence scope

TSV references the upstream [IANA text/tab-separated-values registration](https://www.iana.org/assignments/media-types/text/tab-separated-values).
The selected fixtures exercise tab separators, a name line followed by records,
field text (including literal quotes), equal field counts, nonempty fields in
the published BNF, and line-terminated generation. LF is the fixture's EOL.
The registration defines no CSV quoting escape. A quoted tab still separates
fields; a resulting unequal-width record is outside the selected grammar.
Strict rejection fixtures measure validation of that selected grammar, not a
requirement that every permissive importer reject malformed input.
MIME parameters, character encodings, complete BNF enumeration, header-specific
application semantics and other execution backends remain unmeasured.
The named `parseTsv` and `formatTsv` entry points select this profile explicitly.
The parser requires an LF or CRLF terminator on every line; the writer emits LF
on every line. Both require a header, at least one data record and equal widths of at least
two nonempty fields. Quotes remain literal characters. The existing generic `parse` and `format` delimiter
APIs retain their quoted dialect. The original six dialect fixtures remain in
`formats/tsv-dialect.json`; they receive no standard conformance credit. The nine
selected IANA checks retain their original expected values and denominator.

CSV references [RFC 4180 section 2](https://www.rfc-editor.org/rfc/rfc4180.html#section-2),
an Informational RFC. The selected strict validation profile measures ASCII
ABNF, CRLF record boundaries, equal widths, spaces, empty fields, quoted commas,
CR/LF in quoted fields and doubled quotes. Generation compares legal fixture
bytes; optional choices such as always quoting an empty field are not universal
requirements. Empty input interpreted as zero records, zero-field array
rejection, and array roundtrip identity are implementation conventions, excluded
from the standard score. The ABNF can encode an empty record; it does not
require an empty document to mean zero records. Header interpretation, MIME
parameters, other charsets and a complete requirement inventory remain open.

Workbook's seven native import/save probes remain in **Format implementation
compatibility**, outside **Data format conformance**. Four matching cell values
per path establish only that fixture's interoperability. These paths do not
establish ODF, OOXML, Gnumeric or CSV standard coverage. The reference points to
the implementation probe; no Ziran implementation is presented as a standard.

`evidence/format-scope-before-20261216.json` preserves all three original saved
suite/measurement objects, including the six dialect and seven workbook path
results. Its historical scores are not current standard conformance evidence.

Run focused checks without refreshing other saved reports:

```sh
flock /tmp/zx04-perf.aI5Mzl3l/bench.lock python3 tests/coverage/standards/formats.py --suites csv tsv --output /tmp/ziran-format-scope.json --site
flock /tmp/zx04-perf.aI5Mzl3l/bench.lock python3 tests/coverage/standards/workbook.py --support-prefix /home/wao/.cache/ziran/coverage/workbook-support --output /tmp/ziran-workbook-scope.json --site
python3 tests/coverage/standards/test_format_scope.py
```
