# Spreadsheet regression checks

Run from the SDK root with the development headers and libraries in
[the Gnumeric provider manifest](https://git.waozi.xyz/ziran/gnumeric/src/branch/master/native.json).
A display is unnecessary. For extracted development headers, pass
`-- --support-prefix /path/to/prefix` to the npm command.

```sh
npm run check:workbook
./ziran run tests/workbook/references.ts
```

`run.py` builds a standalone C99 consumer of the formula headers, then a
consumer of the registered native provider. It opens independently authored
CSV, ODS, XLSX and Gnumeric fixtures and compares cell values. CSV, ODS and
Gnumeric saves are decoded with Python CSV, ZIP, gzip and XML readers and
reopened through the provider. The ODS test also checks required and optional
fractional digits. XLSX is import-only. The reference client checks structural
edits and copy behavior using both the C entry and its TypeScript reexport.

These are development regressions. They do not generate coverage reports.
The [format suites](../coverage/standards/README.md) measure selected CSV,
TSV, Gnumeric XML, ODS and XLSX properties independently.

## Reuse decision

The existing BSD-3-Clause `ziran/csv` parser and formatter already implement the
editor's Unicode delimited dialect. The `ziran/formula` parser already knows A1
corners, dollar signs, escaped names, literals and UTF-16 offsets. The portable
document can use both without making the editor inject module callbacks.

[Gnumeric 1.12.57](https://download.gnome.org/sources/gnumeric/1.12/gnumeric-1.12.57.tar.xz)
relocates parsed expression trees with workbook and sheet context in `src/expr.c`.
[GOffice 0.10.57](https://download.gnome.org/sources/goffice/0.10/goffice-0.10.57.tar.xz)
uses GLib and interned format objects in `goffice/utils/go-format.c`. These
GPL-licensed libraries remain native dependencies. No upstream code was copied.
The independent C99 headers share coordinate edits and bounded decimal patterns.
Native CSV type inference, workbook importers, formula evaluation, ODS repacking
and atomic file replacement stay with libspreadsheet and its host provider.
