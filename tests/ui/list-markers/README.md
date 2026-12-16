# Shared list marker regression

Run `python3 tests/ui/list-markers/run.py` from the SDK checkout.

The fixture links the production CSS parser/cascade and native list counter and
marker code. It checks HTML ordered starts, reversed counts, item value resets,
non-item siblings, nested unordered defaults, inherited/initial/unset styles,
invalid declaration preservation, marker suppression and inside/outside placement.
It also checks decimal, leading-zero decimal, alphabetic and Roman representations.
The deterministic font metrics isolate placement from platform font rendering.

Actual native list ink, ordered README numbers and nested bullets are also
inspected in `tests/markdown-document-view`; that suite consumes one portable
image on Linux and the browser. The generic inline fixture independently checks
native wrapping, object positions and pointer hit regions.
