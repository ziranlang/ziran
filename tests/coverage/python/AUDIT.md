# Python inventory audit, 16 December 2026

The initial checked-in `site/coverage/python.html` snapshot contains **686
feature IDs**, of which **469 passed and 217 were untested**. It records 588
passing cases, not 931. The reference remains CPython 3.13.5; neither the
inventory denominator nor its IDs were changed for this work.

| Inventory category | IDs | Passed in that snapshot | Untested |
| --- | ---: | ---: | ---: |
| Grammar nodes and operators | 92 | 92 | 0 |
| Builtins | 144 | 140 | 4 |
| Standard library modules | 290 | 77 | 213 |
| Tkinter and themed Tk exports | 156 | 156 | 0 |
| Selected packages | 4 | 4 | 0 |
| Total | 686 | 469 | 217 |

The four builtin gaps are `builtin.breakpoint`, `builtin.compile`,
`builtin.eval` and `builtin.exec`. The other 213 gaps are the standard-library
IDs marked untested in that snapshot, including platform-specific modules.
They remain in [inventory.json](inventory.json).

At the start of the implementation audit, existing fixtures named 521 distinct
inventory IDs. That includes 52 standard-library IDs absent from the page's
passing set, leaving 165 IDs without fixtures. A fixture's presence is not a
functional pass. A complete reference run is required before replacing the
page's aggregate result.

After the new fixtures, the working tree has 369 programs, 972 fixture-to-ID
associations and 523 distinct fixture targets, with no unknown IDs. There are
163 IDs without fixtures: 159 standard-library entries and the same four
builtins. These are source inventory counts, not replacement passing totals.

This lane adds independent `_sha3` and `_blake2` streaming fixtures, rather
than removing unsupported entries or counting import success. Their hash
results, mutations, copies, parameter boundaries and errors are compared with
CPython. The exception-subclass fixture is a regression check for already
listed builtin IDs. The separate six-frontend SDK example inventory counts
import-table rows and builtin support entries; it is not the 686-feature
Python compatibility denominator.

The inventory SHA-256 at the initial audit was
`4a0a044dd9f24edc8b3b9665fb56884983e404239e536ffaebfb86ec4ab11051`;
the page SHA-256 was
`37d50c9e4e2617d01a5789b0d831f5e1de52f34d014578055a91eaf2065e977d`.
The complete initial 217-ID list is retained in
[initial-untested.json](initial-untested.json), with the snapshot hashes and
summary. The source-fixture comparison is also retained in the task's
`/tmp/python-inventory-audit.json` evidence artifact.
