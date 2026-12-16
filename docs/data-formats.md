# Data formats and library APIs

Ziran shares format processing between applications and API compatibility
libraries. A format core owns parsing and writing. An adapter exposes the names,
objects, defaults and errors of a particular library. Applications compose those
operations into document editing, import and export.

## Shared implementations

| Format | Shared implementation | Related callers |
| --- | --- | --- |
| Markdown | [Text module](https://git.waozi.xyz/ziran/text) | Marked API compatibility, Markdown display and editor views |
| CSV, TSV and delimited text | [CSV module](https://git.waozi.xyz/ziran/csv) | Python `csv.reader` and direct delimited-text callers |
| Gnumeric XML, ODS and XLSX | [Gnumeric document service](https://git.waozi.xyz/ziran/gnumeric) | Native spreadsheet import and editing on Linux, with Gnumeric XML and ODS export |
| Spreadsheet references and number formats | [Formula module](https://ziran-lang.org/core/formula) | Formula editing, range moves and decimal precision in spreadsheet documents |
| JSON | [JSON module](https://git.waozi.xyz/ziran/json) | Language and library adapters that parse or serialize JSON |
| Compressed data | [ZIP module](https://git.waozi.xyz/ziran/zip) | Callers using its compression and checksum operations |

The [core directory](https://ziran-lang.org/core) shows reusable modules and their
direct consumers. A package can expose several entries. Check its public
declarations and manifest for the supported operations.

### Markdown

The shared document parser handles block and inline syntax. Its nodes retain
source text after line-ending normalization. The editor projection tracks
UTF-16 positions for selections and carets. HTML rendering and native UI projection consume the same parsed structure.

```ts
import { parseDocument, renderHtml } from "ziran/text/markdown_format";

const document = parseDocument("# Notes\n\nHello **world**.");
const html = renderHtml(document);
```

The document exposes block and inline nodes through `children`, with `kind`,
`source`, `text` and syntax-specific `attributes`. Apps can traverse these nodes
without adopting Marked's API. Existing Marked callers continue to import
`ziran/text/marked`.

Keep [CommonMark](https://spec.commonmark.org/0.31.2/) and
[GitHub Flavored Markdown](https://github.github.com/gfm/) profiles explicit.
Marked compatibility also includes its token objects, defaults, custom tokenizers,
renderers, hooks and callback timing. Those contracts belong in the Marked
adapter. A Marked result can differ from a CommonMark result for the same input.

### CSV and spreadsheet files

The shared CSV core parses and formats delimited string fields. Python's reader
adds iteration, logical record assembly, dialect selection and Python errors.
A workbook adds sheets, cell types, formulas, styles and import/export actions.

[RFC 4180](https://www.rfc-editor.org/rfc/rfc4180) describes a CSV profile.
TSV and other delimiter choices need their own named test inputs. Specify
line endings, quoting, empty records and malformed-input behavior when comparing
implementations. A round trip alone cannot establish agreement with another
implementation.

The CSV module's `parseRfc4180` and `formatRfc4180` operations select the
explicit ASCII grammar profile with CRLF records. The separate `parseTsv` and
`formatTsv` operations select the
[IANA TSV profile](https://www.iana.org/assignments/media-types/text/tab-separated-values).
It requires a header followed by at least one data record. Every line has the
same number of fields, with at least two nonempty fields per line; quotes are
literal text. Each line must end with LF or CRLF on input, and the writer
terminates every line with LF. Tabs and line breaks inside a field cannot be
escaped with quotes.

```ts
import { parseTsv, formatTsv } from "ziran/csv/csv";

parseTsv('Name\tNote\nPaul\t"hello"\n');
// [["Name", "Note"], ["Paul", '"hello"']]
formatTsv([["Name", "Age"], ["Paul", "23"]]);
// 'Name\tAge\nPaul\t23\n'
```

The existing `parse(text, delimiter)` and `format(rows, delimiter)` operations
retain their Unicode delimited-text behavior. Passing a tab delimiter selects
that API's quoted dialect; it permits quoted tabs and line breaks and omits
the writer's final LF. Use the named TSV profile for the selected IANA grammar.
The TSV coverage report measures nine selected checks, not a complete inventory
of the registration's requirements.

### Spreadsheet documents

The [Formula module](https://ziran-lang.org/core/formula) distinguishes copying
a formula from editing the sheet. Copying respects absolute coordinates.
Inserting rows moves the referenced cells, including fixed coordinates.

```ts
import { relocate, shiftReferences } from "ziran/formula/reference";

const copy = relocate("=A1*$B$2", 2, 1); // =B3*$B$2
shiftReferences(copy, "Sales", { local: true, rows: true, start: 0, count: 1 });
// =B4*$B$3
```

The [Gnumeric document service](https://git.waozi.xyz/ziran/gnumeric) uses
these operations for the portable editor. `createCsvDocument(source, services)`
parses the CSV module's comma-delimited dialect, then evaluates one populated
sheet. `createDocument(sheets, services)` accepts existing sheet data.
The host provides calculation, display formatting and file saving.

On Linux, the native service uses libspreadsheet to import CSV, ODS, XLSX and
Gnumeric XML. It saves CSV from the first sheet and writes ODS and Gnumeric XML.
XLSX is import-only. The [Workbook regression tests](../tests/workbook/README.md)
check application behavior separately from the format inventories.

The following reports group selected properties by import and export. For
spreadsheet files, a ZX client reads independently authored documents. The
export checks inspect the XML and package entries of newly created files.

| Report | Reference | Tested operations |
| --- | --- | --- |
| [CSV](https://ziran-lang.org/coverage/csv) | [RFC 4180 §2](https://www.rfc-editor.org/rfc/rfc4180.html#section-2) | Parse and write the selected ASCII profile |
| [TSV](https://ziran-lang.org/coverage/tsv) | [IANA TSV registration](https://www.iana.org/assignments/media-types/text/tab-separated-values) | Parse and write records with literal quotes |
| [Gnumeric XML](https://ziran-lang.org/coverage/gnumeric) | [Gnumeric 1.12.57 v10 schema](https://gitlab.gnome.org/GNOME/gnumeric/-/blob/a6dc0c3845d8d698b98c710361cd59c487285378/gnumeric.xsd) | Import and export compressed XML |
| [ODS](https://ziran-lang.org/coverage/ods) | OpenDocument 1.2 [schema](https://docs.oasis-open.org/office/v1.2/os/OpenDocument-v1.2-os-part1.html), [formulas](https://docs.oasis-open.org/office/v1.2/os/OpenDocument-v1.2-os-part2.html) and [packages](https://docs.oasis-open.org/office/v1.2/os/OpenDocument-v1.2-os-part3.html) | Import and export spreadsheets |
| [XLSX](https://ziran-lang.org/coverage/xlsx) | [ECMA-376 fifth edition](https://ecma-international.org/publications-and-standards/standards/ecma-376/) | Import Transitional SpreadsheetML. Export remains untested |

## Reading coverage

The [coverage directory](https://ziran-lang.org/coverage) distinguishes format and library reports.

- **Data format conformance** compares input bytes, parsed content and output
  bytes against the selected format specification and its fixtures.
- **Library API compatibility** compares calls, values, types, state and errors
  with a pinned upstream library. Marked and Python CSV belong here.

Each report names its tested profile, implementation, execution target and
reference version. Import and export are separate capabilities. Passing a CSV
parser test establishes neither a complete Python CSV API nor spreadsheet
format fidelity. Unsupported operations remain visible as untested or failing.

When extending an adapter, follow [Adding a Ziran module](../modules/compatibility.md).
Extend the existing format owner and test a direct core caller as well as the
adapter that uses it.
