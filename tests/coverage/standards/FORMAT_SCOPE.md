# Tabular data and spreadsheet profiles

## Inventory refresh

Run `python3 tests/coverage/standards/refresh_formats.py` to reproduce the format inventories. An optional argument gives the directory of original publications verified by `verify_office.py`. The script checks the digests of the sources it uses. Markdown includes published examples and specification headings. CSV and TSV include grammar productions and media type parameters. Spreadsheet inventories count named schema declarations separately from import and export fixtures. The shared ODF document and manifest grammars and the Strict, Transitional and package schemas include declarations outside the fixture workbooks. Unobserved entries remain Untested. These inventories do not establish every prose requirement or formula behavior.

## YAML

The [data-only reader](../../../modules/pyyaml/yaml.c) runs on ZX through a
TypeScript client. [Independent cases](yaml_cases.py) use PyYAML 6.0.2 to
freeze `safe_load` results during refresh. Normal runs read the checked-in
JSON. Comparison preserves string, Boolean, null, array and mapping types and
compares JSON numbers by value. Invalid samples must raise the adapter’s
`ValueError`. The selected profile excludes block scalars, custom constructors,
anchor resolution and writing. Run `python3 tests/coverage/standards/formats.py --suites yaml --output "$TMPDIR/yaml.json"` to measure it.

## Delimited text

TSV references the upstream [IANA text/tab-separated-values registration](https://www.iana.org/assignments/media-types/text/tab-separated-values).
The selected fixtures exercise tab separators, a name line followed by records,
field text (including literal quotes), equal field counts, nonempty fields in
the published BNF, and line-terminated generation. LF is the fixture's EOL.
The registration defines no CSV quoting escape. A quoted tab still separates
fields; a resulting unequal-width record is outside the selected grammar.
Strict rejection fixtures measure validation of that selected grammar, not a
requirement that every permissive importer reject malformed input.
Five grammar probes cover the BNF. Media checks exercise UTF-8, US-ASCII and
7-bit and 8-bit transfer choices. Other encodings and backends remain unmeasured.
The named `parseTsv` and `formatTsv` entry points select this profile explicitly.
The parser requires an LF or CRLF terminator on every line; the writer emits LF
on every line. Both require a header, at least one data record and equal widths of at least
two nonempty fields. Quotes remain literal characters. The existing generic `parse` and `format` delimiter
APIs retain their quoted dialect. The original six dialect fixtures remain in
`formats/tsv-dialect.json`; they receive no standard conformance credit. The nine
selected IANA checks retain their original expected values.

CSV references [RFC 4180 section 2](https://www.rfc-editor.org/rfc/rfc4180.html#section-2),
an Informational RFC. The selected strict validation profile measures ASCII
ABNF, CRLF record boundaries, equal widths, spaces, empty fields, quoted commas,
CR/LF in quoted fields and doubled quotes. Generation compares legal fixture
bytes; optional choices such as always quoting an empty field are not universal
requirements. Empty input interpreted as zero records, zero-field array
rejection, and array roundtrip identity are implementation conventions, excluded
from the standard score. The ABNF can encode an empty record; it does not
require an empty document to mean zero records. Separate media checks exercise header presence and absence, invalid header
choices, UTF-8 and US-ASCII. Other charsets remain unmeasured.

## Spreadsheet files

The inventories in [office.py](office.py) map each property to a schema line
or specification clause. Each direction has its own fixture category. Both use the
same two-sheet example with a sparse row, escaped text, a number, a formula,
a Boolean, two decimal places, a bold heading, a merged range and a hidden row.

| Profile | Reference | Import | Export |
| --- | --- | --- | --- |
| Gnumeric XML | [v10 schema from Gnumeric 1.12.57](https://gitlab.gnome.org/GNOME/gnumeric/-/blob/a6dc0c3845d8d698b98c710361cd59c487285378/gnumeric.xsd) | 11 properties | 12 including the sheet name index |
| ODS | OpenDocument 1.2 [schema](https://docs.oasis-open.org/office/v1.2/os/OpenDocument-v1.2-os-part1.html), [OpenFormula](https://docs.oasis-open.org/office/v1.2/os/OpenDocument-v1.2-os-part2.html) and [packages](https://docs.oasis-open.org/office/v1.2/os/OpenDocument-v1.2-os-part3.html) | 11 properties | 13 including the MIME stream and manifest |
| XLSX | [ECMA-376, fifth edition](https://ecma-international.org/publications-and-standards/standards/ecma-376/), Part 1 §18, Part 2 packaging and Part 4 Transitional schemas | 11 properties | 11 via the Linux Excel saver |

[Source pins](formats/office-pins.json) identify the publications and their
SHA-256 digests. [Input digests](formats/spreadsheet-inputs.json) cover the
independent XML and package parts validated against those schemas. At run time
we compress the Gnumeric XML and assemble the two ZIP packages, then open each
file with the [ZX client](spreadsheet.ts). The client reads cells and styles
through the Linux libspreadsheet provider. For XLSX and ODS, the portable
`ziran/spreadsheet/workbook` C99 reader must also match every import value.
[Schema probes](spreadsheet_cases.py) change individual XML fields, compress
the modified packages, and compare the affected workbook property before and
after the change. Strict and Transitional SpreadsheetML use separate namespaces.
A formula must preserve both its expression and its displayed result to earn
one import pass.

[Gnumeric fragment checks](gnumeric_fragments.py) compare 418 distinct input
pairs with the shared C99 XML reader using a model generated from the pinned
v10 schema. Run `python3 tests/coverage/standards/gnumeric_fragments.py PATH/gnumeric.xsd`
to regenerate the model and fixtures. Anonymous types receive local names so
XMLSchema can check their fields in isolation. Each positive must validate
and its changed field, type value or root must fail validation. The harness
hashes the two input digests in order. Repeated paths count once, as in the
inventory. These checks sample membership and lexical constraints. They do
not verify ordering, multiplicity, rendering or whole-document validity.

[Native C99 model regressions](spreadsheet_model.py) build the portable module
with its `tests/files.c` consumer. The [XLSX](spreadsheet_xlsx.jsonl) and
[ODS](spreadsheet_ods.jsonl) cases identify a document, archive part, zero-based
XML node in document order, optional attribute and the declarations on its
schema path. The XLSX cases use the original or Strict namespaces. Additional
[chart and layout variants](spreadsheet_variants.py) use the module's fixture
packages. Each case opens three documents. Removing the named field must change
the workbook model at the pinned record and value. Moving that field into an
unrelated namespace must give the same complete model as removing it. All three
must open. The change tuple records the model record kind, preceding context,
then the original and changed text at the first difference. These windows are
regression expectations from the reader, not independent specification values.
The artifact digest combines the three binary SHA-256 digests in that order.

A case can exercise the element or attribute and its declared type or group.
Each declaration scores at most once. The 795 XLSX and 220 ODS comparisons
cover 1,203 and 409 such declarations respectively. They check reader behavior
for selected inputs. They do not certify all members of a type, schema validity
of a modified document or visual fidelity.

For ODS field placement, [the checked reader](odf_readers.py) opens
three packages per field. Relax NG independently checks the valid placement,
the same field under another parent and an unrelated field under the original
parent. The reader must identify both misplaced fields and their parents.
[Fragment checks](odf_fragments.py) exercise the remaining named productions
in the shared content and manifest grammars. The native fragment reader must
agree with Relax NG on valid and invalid inputs. One example can exercise both
a production and its member. These checks cover the pinned inventory, including
shared ODF types, without implying full spreadsheet or formula support.

The [XLSX part reader](../../../src/documents/xlsx_structure.c) checks parent
and namespace membership for SpreadsheetML and drawing fields in ZIP entries.
Run `python3 tests/coverage/standards/spreadsheet_xsd.py "$cache"` with the
pinned `ecma1.zip` and `ecma4.zip` to regenerate the C table and compressed
examples. During refresh, libxml2 XMLSchema must accept the original part and
reject both the field under `themeManager` and a foreign namespace replacement.
Each test requires the C reader to return both exact diagnostics. As with ODS,
the digest combines SHA-256 hashes of the three inputs in order. The isolated
parts do not exercise workbook relationships, cell display or drawing layout.
The normal portable import checks above still open complete workbooks. The ZX
client also reopens the freshly saved Excel workbook with the portable reader.
Both files must match the same eleven expectations for import credit.

[Named fragment tests](spreadsheet_fragments.py) compare the remaining XLSX
inventory entries with XMLSchema. To regenerate the pairs, run
`python3 tests/coverage/standards/spreadsheet_fragments.py "$cache"` with all
three pinned ECMA archives, including `ecma2.zip` for OPC. The shared
[generator](ooxml_fragments.py) exposes types and groups through temporary
schema elements, retaining the original names of global elements. OPC tests
cover ECMA fields and exclude external Dublin Core imports. Each declaration
has a distinct valid and invalid pair. The native reader must accept the first
and reject the second. Each artifact hashes the two binary SHA-256 digests in
that order. These checks sample field membership and lexical constraints.
They do not certify sequence order, repetition limits or rendering fidelity.

Export starts from a new document. A [separate reader](spreadsheet.py) inspects
typed XML values, cell positions, style references and package entries without
reopening the output through the writer. Measurements pin the SDK client,
compiler, interpreter, libspreadsheet and applicable plugin, plus input and
saved files. Timestamps can change the binary export hash across runs.

These percentages describe selected file properties. They do not measure
complete schema validity of generated files, other execution targets, all drawings,
charts or formulas, complete Strict OOXML support or the Gnumeric application API. The
[Workbook regressions](../../workbook/README.md) run separately.

## Historical evidence

`evidence/format-scope-before-20261216.json` preserves all three original saved
suite/measurement objects, including the six dialect and seven workbook path
results. Its historical scores are not current standard conformance evidence.

Run focused checks without refreshing other saved reports:

```sh
python3 tests/coverage/standards/formats.py --suites csv tsv gnumeric ods xlsx --output /tmp/ziran-format-scope.json --site
python3 tests/coverage/standards/test_format_scope.py
```
