# Markdown evidence and shared implementation

CommonMark 0.31.2 and the published GFM 0.29-gfm are distinguishable dialects
of the same `modules/text` C99 block parser, inline parser, token/document tree
and renderer. `markdown_format.c` exposes the neutral document API;
`marked.c` retains Marked 18.4.1 defaults, callbacks and serialization over
the same grammar. There is no second parser or fallback renderer.

The original shared core already ported Marked's grammar under its MIT license.
We extended it rather than introducing cmark as a runtime dependency: cmark-gfm
is an independent verification tool only. Its reference C99 implementation and
BSD/MIT notices were inspected for semantics, fixture flags and portability.
Named entities use the complete 2,125 semicolon names from CPython 3.13.0's HTML5
table (PSF license, retained in the text package), with a binary name lookup.
No host HTML parser is needed to parse Markdown on any execution target.

`gfm: false` selects CommonMark; `gfm: true` selects GFM rules and enables its
extensions by default. `autolinks` and `tagfilter` explicitly select those
extensions. `breaks` and `pedantic` are existing opt-in compatibility policies;
official examples use neither. Serialization emits exact spec HTML for the
format API and preserves Marked's independent HTML policy for its adapter.

## Official example protocol

The complete CommonMark JSON has 652 numbered examples. The published GFM page
has 677. Its page bytes are pinned, and `markdown_fixtures.py` reproducibly
extracts both code columns, preserving HTML entity decoding, space spans and
the specification's visible-tab notation. This decodes the fixture container;
observed parser HTML is never normalized.

The older cmark-gfm 0.29.0.gfm.0 test text has 673 examples. Its upstream
`test/spec_tests.py` passes `test['extensions']` into the converter (line 44),
and reads those flags from each example fence (lines 90–115). In particular,
base examples retain bare URLs and script tags, while extension examples link
bare URLs and filter tags. One all-extensions configuration cannot reproduce
both sets of HTML. Our fixture metadata records exact input/HTML matches with
that release's flags; newer published examples retain section provenance.
Upstream `disabled` task examples are included and executed here.

This protocol is independent of the public API's default all-extensions GFM
mode. Mixed documents are separately checked against a pinned cmark-gfm build.
Neither an example pass nor that small differential regression establishes all
prose requirements, arbitrary-input correctness or GitHub sanitization.

The independent cmark-gfm 0.29.0.gfm.14 reference at commit
`7fe8904ee31fa24b772ae565c4908b1394850de6` agrees byte for byte on 8 of the 11
mixed documents. Its raw output is preserved in `marked/format_reference.json`.
Two differences are checkbox attribute order and self-closing syntax: published
GFM examples 279/280 require our output. The third also leaves task markers
literal inside a blockquote. The task-list definition applies to list items
whose first paragraph begins with a task marker, without excluding blockquotes.
Source inspection suggests a reference offset bug: its
[`open_tasklist_item`](https://github.com/github/cmark-gfm/blob/7fe8904ee31fa24b772ae565c4908b1394850de6/extensions/tasklist.c#L74)
calls `scan_tasklist(input, len, 0)` instead of using the parser's position
after the quote prefix. This is a source-based diagnosis, not an upstream
acknowledgment. The separately reviewed mixed expectations in
`marked/format_cases.json` follow the specification and retain all 11 inputs.
The original differential remains 8/11; no HTML or DOM normalization is applied.

## Reproduction

Run builds and tests through `desktop_run(project=ziran)` with the shared lock:

```sh
python3 tests/coverage/standards/markdown_fixtures.py
flock /tmp/zx01-perf.aI5Mzl3l/bench.lock python3 tests/coverage/standards/formats.py --suites commonmark gfm --markdown-backends --output /tmp/markdown-all-paths.json
flock /tmp/zx01-perf.aI5Mzl3l/bench.lock python3 tests/coverage/marked/format_run.py
flock /tmp/zx01-perf.aI5Mzl3l/bench.lock python3 tests/coverage/standards/markdown_mixed.py --markdown-backends --output /tmp/markdown-mixed.json
flock /tmp/zx01-perf.aI5Mzl3l/bench.lock npm run coverage:marked -- --output /tmp/marked.json
```

The format runner compiles the shared C99 bodies into an actual ZX image from
a TypeScript caller. It executes every official example with the C interpreter,
native emitted code, portable JavaScript runtime and headless Chromium. Each
backend compares the original spec HTML independently. Marked uses its own
pinned package as API oracle, separately from these format scores.

Historical authored GFM fixtures and pre-change observations remain separate.
The pinned example corpus is complete; the inventory of prose requirements is
not. `inventory_complete: false` continues to reflect that limitation.

Recorded command IDs, source/corpus digests, resource peaks and raw reports
are indexed in [the verification record](evidence/markdown-20261216.json).
The original four-path report is immutable, including its inherited old GFM
display label. A later ZX check verifies the corrected complete-corpus label;
the record discloses the metadata-only runner hash change separately.

`markdown_mixed.py` also reports all 677 published HTML columns against uniform
default GFM options. This diagnostic keeps the base-example/extension-protocol
differences visible; it does not replace or contribute to the official score.
The measured uniform result is 669/677: base raw-HTML examples 140, 141, 142,
145 and 147 are filtered, and base autolink examples 617, 620 and 621 become
links. All eight exact differences remain in the saved diagnostic. The reviewed
mixed-document regression passes all 11 cases on each of the four paths.
Use `--reference /path/to/cmark-gfm` to independently verify the frozen reference
HTML. Its archive URL, digest, source commit, arguments and measured binary
digest are recorded in `marked/format_reference.json`. Build it out of tree with
`cmake -DCMARK_TESTS=OFF -DCMARK_SHARED=OFF -DCMAKE_BUILD_TYPE=Release`, then
`cmake --build <build-directory> -j1`. It is never linked into the product.
