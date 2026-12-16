# Data formats and library APIs

Ziran shares format processing between applications and API compatibility
libraries. A format core owns parsing and writing. An adapter exposes the names,
objects, defaults and errors of a particular library. Applications compose those
operations into document editing, import and export.

## Shared implementations

| Format | Shared implementation | Related callers |
| --- | --- | --- |
| Markdown | [Text module](../modules/text/README.md) | Marked API compatibility, Markdown display and editor views |
| CSV, TSV and delimited text | [CSV module](../modules/csv/README.md) | Python `csv.reader` and direct delimited-text callers |
| Workbook files | [Gnumeric bindings](../modules/gnumeric/README.md) | Native workbook import and export, including CSV |
| JSON | [JSON module](../modules/json/README.md) | Language and library adapters that parse or serialize JSON |
| Compressed data | [ZIP module](../modules/zip/README.md) | Callers using its compression and checksum operations |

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

[Gnumeric bindings](../modules/gnumeric/README.md) use the native Gnumeric library
for document operations. Support provided by that host library does not establish
a portable implementation of ODS or XLSX. Measure those formats through the
actual importer or exporter and identify the host used.

## Reading coverage

The [coverage directory](https://ziran-lang.org/coverage) separates three questions.

- **Data format conformance** compares input bytes, parsed content and output
  bytes against the selected format specification and its fixtures.
- **Library API compatibility** compares calls, values, types, state and errors
  with a pinned upstream library. Marked and Python CSV belong here.
- **Application behavior** checks what a user can open, edit, save and reopen,
  including information the application preserves or loses.

Each report names its tested profile, implementation, execution target and
reference version. Import and export are separate capabilities. Passing a CSV
parser test establishes neither a complete Python CSV API nor spreadsheet
format fidelity. Unsupported operations remain visible as untested or failing.

When extending an adapter, follow [Adding a Ziran module](../modules/compatibility.md).
Extend the existing format owner and test a direct core caller as well as the
adapter that uses it.
