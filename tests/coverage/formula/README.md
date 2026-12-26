# Spreadsheet function inventory

`inventory.tsv` combines the 653 distinct function names observed in Workbook's
Linux and portable engines on 23 December 2026 with the 392 named function
headings in [OpenFormula 1.3, sections 6.5 through 6.20](https://docs.oasis-open.org/office/OpenDocument/v1.3/os/part4-formula/OpenDocument-v1.3-os-part4-formula.html).
The columns give the name, standard section (`-` for extensions) and membership
in the Workbook list. Operators and general headings are excluded.

From the SDK root, run `python3 tests/coverage/formula/run.py` with a clean
Formula checkout. The script builds the test engine, checks the inventory
examples and joins the compiled registry and case index to both lists. Use
`--check` at the recorded Formula revision to compare without writing.
`registry.tsv` records the Formula revision, then each name, status and matching
case files. A case mention can be nested or exercise an error. Function status
and case references are separate from the format conformance counts.

The ODS report includes the combined table. The Gnumeric and XLSX reports
link to it. Run `python3 tests/coverage/formula/check.py` after refreshing the
reports to verify the table, states, test references and links.
