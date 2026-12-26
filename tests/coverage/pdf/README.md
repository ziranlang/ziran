# PDF reader coverage

Run `python3 tests/coverage/pdf/refresh.py [archive.zip]` to rebuild the inventory.
The generator verifies the archive SHA-256 before enumerating every object/key
pair in the pinned PDF Association Arlington PDF Model `tsv/latest` tables.
Names and type summaries are derived from those tables under Apache-2.0
(see ARLINGTON-LICENSE.txt). The additional 73 content operators follow
ISO 32000-2 Annex A. Reader contracts cover behavior outside individual keys.
This counts declarations, without claiming every ISO requirement, condition,
version, operand combination or extension is represented.

Run `python3 tests/coverage/pdf/run.py --suites pdf --output "$TMPDIR/pdf.json"`.
Use `--inventory-only` for an all-untested report. The native probe links the
same C99 reader used by the Linux provider and receives hand-authored PDF files
with classic cross-reference tables. Expected page boxes, text and pixel colors
are independent of the implementation. This does not measure the ZX bridge,
Android, web or interactive navigation. Passing one case is evidence for that
particular behavior only. The site is maintained separately.

Every content operator has an observation. The operator checks cover visible
output and extracted text. For non-painting marked-content points, rendering
intent, flatness and compatibility sections, the assertion is limited to safe
processing and preservation of adjacent marks. It does not measure accessibility
trees, device halftoning, ICC intent mapping or recognition of ignored tokens.
The additional dictionary probes change page inheritance, references, graphics
state, shading, annotation appearance, fonts and image decoding independently.

For an independent integration check, build `build/ziran-compile` and
`build/ziran-run`, then run `python3 tests/coverage/pdf/test_client.py`.
This compiles a TypeScript client with its own PDF resource into a ZX image
and calls `readPage` through the Linux service. Its assertions earn no extra
inventory credit.

The Linux annotation checks require `libqpdf.so.30` for metadata and Poppler
GLib ABI 8 for painting. Across 24 subtypes, the fixtures change one field
at a time and compare decoded values, including original flags and PDF dates.
Separate pixel comparisons vary normal appearance streams, selected states and
optional content visibility. Highlight appearance forms include an explicit
blend mode. These probes do not test interactive actions, attachment playback,
3D model decoding, printing or an entire subtype's conformance. The ZX client
also checks multiple annotations, Unicode text, border styles and empty pages.
