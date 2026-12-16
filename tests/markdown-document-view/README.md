# Markdown document view consumer regression

Run from the SDK checkout:

```sh
python3 tests/markdown-document-view/run.py
python3 tests/markdown-document-view/run.py --render --artifacts /tmp/markdown-document-check
```

The first command checks actual portable C99 MarkdownView and
MarkdownDocumentView output against authored README expectations. The checks
cover structure, nested and ordered lists, disabled task states, tables, code,
entities, reference/relative/fragment destinations, image metadata, HTML content,
script/event exclusion, immutable parsed input, options and fresh link/image callbacks.
It does not import or copy a Markdown parser or infer expected results from it.
The private C cache probe also verifies reuse, option separation, LRU eviction,
the retained unit budget and uncached rendering of oversized documents. The HTML
consumer checks embedded NUL handling and numeric references directly.

The render command builds one ZX image and consumes it on Linux in a private
Xvfb display and in the headless browser web host. The native check asserts that
the initial document viewport contains content at both widths, catching text
hoisting that leaves the heading below a large blank region. Browser assertions inspect
the actual rendered document, visible emphasis/list styles and checkbox alignment,
and verify that script content did not execute.
Phone and wide viewport screenshots are retained only when an external artifact directory is supplied.
This is a component consumer regression, not CommonMark/GFM conformance coverage.
No installed application is changed. The render check needs Xvfb, Chromium and
the checkout's Playwright dependency, xdotool and ImageMagick for native screenshots.
