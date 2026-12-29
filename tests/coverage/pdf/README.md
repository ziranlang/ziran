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
Use `--inventory-only` for an all-untested report. The native probe links the shared
C99 reader with Cairo and zlib. Fixtures include classic cross-reference tables,
compressed object streams, predicted cross-reference streams and incremental
updates. Expected page boxes, text and pixel colors are independent of the
implementation. The site is maintained separately.

Run `python3 tests/coverage/pdf/test_targets.py wasm` with Emscripten and Node,
or `python3 tests/coverage/pdf/test_targets.py android` with NDK 28.2.13676358,
the prepared Android Cairo dependencies and the attached Moto e6 play. Each
runs the same assertions against `reader.c` and `probe.c`. The Android test
removes its temporary executable. These runs do not change the Linux score.

Run `python3 tests/coverage/pdf/test_pages.py` with pypdf and PyMuPDF for
nested page trees, all four rotations and two physical unit sizes. MuPDF
matched the physical sizes and all 69,120 RGB pixels. pypdf matched the
five page rectangles, rotation and user unit on each layout and 960 link
targets in two orders. Production boxes are metadata checks. The regular
suite also exercises malformed selected branches, sibling isolation,
zoom-dependent layers and two 6,200-page navigation cases.

`python3 tests/coverage/pdf/benchmark_links.py --compare 295bfae` compares
optimized Linux page reads against the previous PDF reader. Each of six
alternating pairs uses one warm-up and nine timed reads per binary. The
probe verifies all 14,400 pixels, page size, text, annotation count and
every link target and fit outside the timed interval. For a 1,500-page
fixture, medians of batch medians in milliseconds were 4.3485 to 0.5520
for 480 descending links and 4.6605 to 0.5860 for ascending links. One link
measured 0.2085 to 0.2105. These timings cover the generated index page only.

Against `74c9899`, the token boundary table reduced the median single-link
read from 0.1750 to 0.1395 ms on the same fixture. Descending and ascending
links went from 0.4015 to 0.3310 ms and 0.4035 to 0.3315 ms. Reading all 480
Screen actions went from 0.4245 to 0.3630 ms. All 256 input bytes retained
the previous delimiter classification.

`python3 tests/coverage/pdf/test_outlines.py` checks the open and collapsed
bookmark trees against pypdf and MuPDF. MuPDF also checks styles and both
page rasters. The reader suite varies sibling and parent references, counts,
structure elements, unsafe actions and traversal limits. It checks named
destinations in both orders and after missing, duplicate and malformed keys.

`python3 tests/coverage/pdf/benchmark_links.py --compare d615bd9` adds 480
named links with the same expected destinations and raster as the descending
index. The median fell from 0.8850 to 0.3535 ms with the name index and
faster generation-zero reference parsing. Single links measured 0.1415 to
0.1060 ms, descending links 0.3220 to 0.2920 ms, ascending links 0.3295 to
0.2995 ms and Screen actions 0.3720 to 0.3255 ms.

`test_outlines.py` also checks two circular articles with pypdf and compares
the first page raster with MuPDF. The reader checks page order independently
of thread order, including a single-region circuit, stale references, missing
owners, colliding object numbers and the 1,024-region boundary.

`python3 tests/coverage/pdf/benchmark_links.py --compare 6f880cb` measured
480 repeated destinations at 0.3095 to 0.2905 ms. Single, descending,
ascending, Screen and named link medians changed by at most 0.007 ms.
Reading 480 article regions alongside 480 descending links took 0.4500 ms
versus 0.3355 ms when the older reader ignored the article. The benchmark
checks every new rectangle and page position outside the timed interval.

`test_pages.py` compares the opening destination, title, viewer preferences
and selected page boxes with pypdf. MuPDF verifies that requesting page zero
still gives the same pixels when the opening destination points to page one.
Spread checks cover both binding directions. `test_links.py` exercises
out-of-order ranges, overlapping keys and malformed limits after valid hits.

`python3 tests/coverage/pdf/benchmark_links.py --compare 01d8b51` measured
480 links across 240 destination branches in a 1,500-page document. Across
six alternating pairs the median fell from 0.8370 to 0.3640 ms (2.30×).
Each run checks all 480 targets and 14,400 pixels. Single, ascending,
descending, Screen, flat named, repeated and article controls changed by
at most 0.009 ms.

`test_pages.py` checks all twelve transition styles, page dwell time,
effect duration, applicable motion parameters and unchanged page pixels
against MuPDF. pypdf checks Fly scale and opacity and resolves 960 legacy
named links in both page orders. Malformed and duplicate names are covered
separately in `test_links.py`.

`python3 tests/coverage/pdf/benchmark_links.py --compare 3e71453` measured
480 legacy named links on a 1,500-page document. The median of six alternating
pairs dropped from 0.6130 to 0.3405 ms (1.80×). The largest increase among
the controls was 0.010 ms for Screen actions. Each run checks every target
and all 14,400 pixels.

`test_pages.py` compares document properties with pypdf and MuPDF, checks
calendar dates and offsets, and verifies unchanged page pixels. pypdf also
resolves all 480 links across two 2,048-entry destination lists. The link
checks exercise both search directions and the 4,096-entry index limit.

`python3 tests/coverage/pdf/benchmark_links.py --compare 83de7a4` measured
480 links across two 1,024-entry lists in a 1,500-page document. Across six
alternating pairs the median fell from 1.3705 to 0.4065 ms (3.37×). The
largest control increase was 0.0135 ms for ascending direct links. Each run
checks all targets and 14,400 pixels.

`test_files.py` checks portfolio column order, typed item values, prefixes,
file-derived fields and exact opening keys. `test_pages.py` runs the pypdf
comparison for fields, sort priorities and rows, and checks the embedded
names and cover raster with MuPDF. The native and web client fixture keeps
portfolio rows separate from other associations of the same file.

`python3 tests/coverage/pdf/benchmark_links.py --compare 37607cf` measured
480 links across four 1,280-entry destination lists. Six alternating pairs
reduced the median from 1.2125 to 0.5415 ms (2.24×). The largest control
increase was 0.021 ms for descending direct links. Each run checks every
target and 14,400 pixels. pypdf independently resolved all 480 targets.

`test_files.py` checks nested folders, repeated file names, parent links,
cycles, IDs, field values, layout and colors. `test_pages.py` runs the
independent pypdf and MuPDF comparisons, including 16,384 numeric cells
and all 14,400 cover pixels on a 256-file portfolio.

`python3 tests/coverage/pdf/benchmark_links.py --portfolio --compare c079b23`
measured six alternating pairs. The 64-column median fell from 1.9855 to
0.7695 ms (2.58×). Four columns took 0.1010 to 0.0985 ms. Single-link and
480-link controls rose by 0.0115 and 0.0090 ms respectively. Cell and pixel
comparisons run outside the timed read.

Print fixtures check inclusive page ranges, enforced scaling, duplex, tray
selection and copies. pypdf supplies the page selection and guide dictionaries
for an independent comparison of four rectangles, colors, widths and patterns.
MuPDF verifies that the full page remains free of guide strokes.

`python3 tests/coverage/pdf/benchmark_links.py --compare 0346cc6` measured
480 links across 16 leaves of 720 entries in six alternating pairs. Median
read time fell from 1.799 to 0.777 ms. Single links took 0.108 versus 0.1085 ms,
dense direct links 0.307 versus 0.299 ms and ascending links 0.3195 versus
0.3055 ms. pypdf also checks all targets at 1,024 entries per leaf, where the
previous reader failed verification. The index still uses at most 4,096 slots.

`python3 tests/coverage/pdf/test_pages.py --requirements-only` checks 145
Arlington keys across 27 requirement types, catalog selection and handlers.
pypdf compares declared versions, extension levels, penalties, ordered handlers
and signature or encryption target references. MuPDF compares all 38,400 pixels
across both timed pages and a third page with extension dictionaries.

`python3 tests/coverage/pdf/benchmark_links.py --requirements --compare 05c781e --pairs 30`
compares a reader that skipped declarations with one that returns them. Median
page times rose from 2.9 to 3.2 µs for one requirement and 2.9 to 9.5 µs for
all 27. Single-link and 480-link controls went from 104.8 to 107.6 µs and
294.3 to 278.6 µs. An initial six-pair run gave 110.1 to 106.3 µs and 292.3
to 318.3 µs for those controls, so neither change was consistent.

`python3 tests/coverage/pdf/test_pages.py --output-only` checks page and catalog
output intent selection, partial results and embedded ICC headers. The reference
checks use pypdf, Pillow with Little CMS, and MuPDF to compare profile attributes,
stream bytes and full-page pixels for raw and compressed gray and sRGB profiles.
The coverage driver builds a deterministic gray profile without Pillow.

For external profile references, pypdf independently supplies the name, color
space, binary version and checksum, colorant order and URL order. MuPDF checks
all 9,600 page pixels. Malformed lists and stale references have separate
analytical expectations.

`python3 tests/coverage/pdf/benchmark_links.py --profiles --compare f79becb`
checks all 14,400 pixels in both readers and the reference fields in the new
reader. The older reader marked external references incomplete. Across six
alternating pairs, median page time rose from 3.4 to 3.9 µs for external
references. Raw and compressed profiles stayed at 3.4 and 4.0 µs respectively.
Single-link time went from 112 to 102.8 µs and 480 links from 309.7 to 303.4 µs.

`python3 tests/coverage/pdf/benchmark_links.py --profiles --compare 8b5c4b2`
checks all pixels in both versions and the newly exposed profile in the current
reader. In two runs of six alternating pairs each, raw profile inspection added
0–0.5 µs and compressed inspection added 1.0–1.1 µs to the rounded median.
The 480-link control went from 0.2946 to 0.3132 ms in the first run and stayed
at 0.3024 ms in the second. Single-link medians increased by 1.3–2.3 µs.

`python3 tests/coverage/pdf/test_pages.py --geo-only` checks rectilinear and
geospatial viewports. pypdf provides the registration points for independent
page interpolation and row-vector multiplication. The tests vary each matrix
coefficient, verify geographic and projected precedence, and compare all pixels
with MuPDF. See the [PDF 2.0 corrections to Table 269](https://pdf-issues.pdfa.org/32000-2-2020/clause12.html).

`python3 tests/coverage/pdf/benchmark_links.py --maps --compare 488b6c0`
checks the raster in both readers and every new map registration. The earlier
reader skipped these registrations. Across six alternating pairs, one map took
0.003 ms in both readers and 16 maps took 0.0105 versus 0.0115 ms. Single and
480-link controls took 0.107 versus 0.1065 and 0.282 versus 0.286 ms.

The viewport cases read page-local scales, reversed corners, indirect unit
chains, format options, omitted Y and origin, and malformed neighboring entries.
`test_pages.py` independently computes the 40 m by 1,500 cm drawing extent and
600 square metres from pypdf objects and compares the full raster with MuPDF.
It also checks all 48 named links across two 4,200-entry leaves against pypdf.

`python3 tests/coverage/pdf/benchmark_links.py --compare 108a44b` alternates
six pairs of runs. The large-list median fell from 1.501 to 0.4645 ms with
the same 4,096 checkpoints. Direct 480-link reads took 0.303 versus 0.2975 ms,
ascending reads 0.3065 versus 0.3185 ms and single links 0.1065 versus 0.111 ms.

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
and calls `readPage` through the Linux service. Add `--web` to check that
the packaged ZX image is byte-identical and run its WebAssembly service in
Node. The test compares page and object data, checks image replacement and
checks each provider's image type. It does not exercise browser display or an
Android app. Integration assertions earn no extra inventory credit.

Run `python3 tests/coverage/pdf/test_widgets.py` with pypdf, PyMuPDF,
ReportLab and Poppler. Two destination choices for activation and each of ten
widget events give 22 page targets checked against pypdf and MuPDF. ReportLab
checks Helvetica advances and ascent minus descent for the four split caption
positions. MuPDF checks that the authored appearance pixels remain unchanged.
The optimized page probe checks stored and default field values
against pypdf and widget names, types, flags, values and options against
MuPDF for seven widget kinds in merged and separate dictionaries. All 134,400
pixels matched Poppler. MuPDF matched the 12 non-signature pages and painted
its own graphic on the two unsigned signature widgets. The reader displays
their authored normal appearance. No signature validity is inferred.
Eight icon fixtures compare decoded Form streams against pypdf and MuPDF.
Hand-calculated rectangles exercise scaling conditions, aspect ratio, alignment
and border insets. Authored appearance streams place the icon at those known
rectangles. MuPDF and Poppler independently render each page for exact pixel
comparison. This tests the fit calculation separately from appearance painting.
Another 14 push button fixtures cover all seven caption positions on merged
and separate widgets. pypdf checks rotation, highlight mode, placement and
three captions. MuPDF confirms the normal caption and colors. Poppler checks
all 134,400 additional pixels against the authored normal appearance.
The page suite also checks inherited values, malformed field paths, repeated
exports, multiple selections and separate appearance states within a radio group.

`python3 tests/coverage/pdf/benchmark_widgets.py` compares the original widget
reader `c7f0712` with the checkout. It compares all shared widget fields and exact
RGB bytes on 14 form fixtures and five generated page sizes. When comparing
against readers without appearance fields, it also verifies the new default
highlight and absent appearance dictionary on those fixtures.
Six alternating pairs use one warm-up and nine timed `pdf_read_page` calls
per binary. Each read checks annotation positions, every pixel, field values,
qualified names, inherited flags and default appearance outside the timer.
Linux median batch results in milliseconds for `9bcf06b` exclude ZX
serialization and display.

| Widgets | c7f0712 | 9bcf06b |
| ---: | ---: | ---: |
| 1 | 0.003855 | 0.003435 |
| 8 | 0.010440 | 0.008010 |
| 128 | 0.116925 | 0.083160 |
| 512 | 0.462861 | 0.328245 |
| 1,024 | 0.923543 | 0.669072 |

A separate `--compare 947aca8` run estimates residual cost against the
pre-widget reader. At 512 and 1,024 widgets, times went from 0.312781 to
0.341711 ms and 0.631917 to 0.702387 ms. That revision only supports the
annotation and raster checks and cannot supply equivalent widget records.

Use `python3 tests/coverage/pdf/benchmark_widgets.py --compare a52c5e6 --icons`
for buttons sharing a compressed Form. The timer covers the complete page read.
Outside the timer, the harness checks every fitted rectangle, decoded length,
object number, shared widget field and RGB pixel. The baseline predates icon
extraction. These pages isolate metadata costs by omitting appearance streams.

Use `python3 tests/coverage/pdf/benchmark_widgets.py --compare 8c2bc04` with
and without `--borders` to measure dashed and plain widgets. Both revisions
check width, widget records and RGB. The new reader also checks each dashed
style and pattern outside the timer.

Run `python3 tests/coverage/pdf/annotations.py` with pypdf and PyMuPDF for
an independent comparison of the optimized C99 probe against 54 geometry fixtures.
pypdf checks the stored values, including Link quadrilaterals. MuPDF checks
non-link vertices, pen strokes, rectangle differences and fill channels.
A further 40 fixtures cover all ten ending styles. MuPDF confirms paired
endings for Line, PolyLine and Polygon. pypdf checks those pairs, the single
FreeText callout ending and a separate line with leader and caption fields.
Thirty more fixtures compare widths, dashes, styles and integer cloud effects
with MuPDF and pypdf. pypdf independently checks the legacy corner radii and
fractional intensity because MuPDF rounds the cloud value.
The page suite also checks stale references, malformed arrays and the shared
coordinate limit. These checks measure metadata extraction only.

Across 28 annotation subtypes, the fixtures change one field
at a time and compare decoded values, including original flags and PDF dates.
Page tests cover inconsistent Type and P declarations, structure keys, language,
blend mode and fill opacity. Markup cases decode compressed UTF-8 rich text,
resolve forward references, reject stale generations and distinguish grouped
annotations from ordinary replies. The client checks both directions of a
popup link. Metadata assertions do not establish synthesis of appearances.
Separate pixel comparisons vary normal appearance streams, selected states and
optional content visibility. Highlight appearance forms include an explicit
blend mode. These probes do not test interactive actions, attachment playback,
3D model decoding, printing or an entire subtype's conformance. The ZX client
also checks multiple annotations, Unicode text, border styles and empty pages.

`python3 tests/coverage/pdf/test_links.py` uses pypdf to check the named
page destination and Poppler to confirm the URI with its base. The reader
suite varies destination modes and operands, parent and name trees, binary
keys, stale references and unsupported actions. The ZX client checks link
indices, nullable coordinates and page isolation. Action chains exercise
shared dictionaries, nested arrays, cycles, depth and count limits, named
page commands and remote references. pypdf checks the independent branch
ordering and nested URI in the source fixture. For embedded navigation,
pypdf uses the declared key to extract a real child PDF and verifies the
text at the target page. The reader checks the declared route and preserves
the outer page. Separate fixtures vary parent and child steps, binary keys,
Unicode annotation names, local navigation after GoToE, cycles and limits. It also checks destinations
for page open and close and all nine Screen triggers. Poppler and the reader
compare full page rasters against the expected red square, drawn either in
page content or by the Screen's normal appearance. The `screens` benchmark
checks 480 indexed GoTo targets on 1,500 pages. Revisions before `pageActions`
only verify annotations and pixels for that workload.

`python3 tests/coverage/pdf/test_marked.py` checks inline plain, Unicode and
empty replacement strings with Poppler. The reader suite compares original
and tagged page pixels, exercises parent-tree lookup across pages and forms,
and checks that wrong IDs, streams or generations cannot replace the text.
The ZX client also checks hidden and visible replacement strings.

`python3 tests/coverage/pdf/test_labels.py` checks twelve expected page labels
against pypdf. The reader suite also checks number-tree boundaries, Unicode
prefixes, missing styles, cycles, malformed ranges and oversized counters.
The ZX client verifies that page labels change across a numbering restart.

`python3 tests/coverage/pdf/test_files.py` independently checks the Unicode
filenames of embedded files in both a nested name tree and a file attachment
using Poppler `pdfdetach -list`. The reader suite varies file specification,
stream and parameter metadata and checks associated files on all 28 annotation
subtypes. Pixel and ownership checks cover invoked forms, annotation appearances,
images and masks, including nested, repeated, unused and hidden forms.
Structure fixtures exercise root and ancestor associations, reciprocal links,
object references, hidden tags, cycles and ownership across page boundaries.
Repeated links preserve their source and order. Broken references,
cycles, conflicting streams and the association limit exercise `filesComplete`.
These checks cover discovery and metadata only. They do not verify payloads.

## Interpreting the Linux score

`npm run coverage:pdf -- --require-complete --output "$TMPDIR/pdf.json"`
checks 4,046 distinct entries. The summary counts distinct features with passing page observations under
`page_verified_features`. `structural_only_features` counts passing structural
features without a passing page observation, even when checks overlap.
The reader report separates `page_behavior_cases` and
`object_structure_cases`. A full inventory score leaves
`requirement_inventory_complete` false.

`refresh.py` also derives `constraints.json` from the pinned archive. The
Python fixtures use these constraints and the published type declarations,
without importing the reader's generator or its compiled tables. For each
of 613 models the probe reads four isolated objects by number. The oracle
compares decoded values, array positions, wildcard matches and references.
Variants include invalid choices or types, omitted keys and reversed reference
constraints where applicable. The objects deliberately isolate fields from
page traversal. They may violate cross-field and version rules. In particular,
reading a key on a multimedia, encryption or signature dictionary establishes
no playback, password handling or signature verification behavior.

The separately compiled ZX client also checks `readObject` against reachable
objects, missing required fields, the wrong container and invalid requests.

`python3 tests/coverage/pdf/cal_reference.py` regenerates fixed swatches
with Little CMS 2 chromatic adaptation and the [W3C sRGB transform](https://www.w3.org/TR/css-color-4/#color-conversion-code).
The focused suite uses the fixed bytes without linking Little CMS. CalGray
adapts neutral values to neutral output for both D50 and D65. CalRGB checks
vary the illuminant independently of the matrix. Nonzero BlackPoint images
are skipped and receive no behavior credit for black-point compensation.

The indexed color checks compare packed samples, device base spaces,
string and compressed stream palettes, reversed Decode, raw color keys,
clamping and named color resources for vector fills and strokes. Device
spaces are checked as both names and single-element arrays.

The image checks include one-bit stencils over a contrasting background,
reversed Decode, padded scanlines, inline abbreviations and interpolated
edges. Explicit mask streams exercise independent scaling, inversion, row padding,
Flate and PNG predictors. Color-key bounds apply before Decode. Separate DeviceGray soft masks over contrasting colors measure
opacity, scanline packing, independent scaling and filtering, matte removal,
graphics-state opacity and Flate predictors. Invalid mask dictionaries and
truncated samples must not paint opaque color. Embedded alpha is untested.

`python3 tests/coverage/pdf/benchmark.py` times `pdf_read_page` on a generated
2048 × 2048 uncompressed 8-bit DeviceGray scan. It verifies every RGB pixel
and page metadata outside the timed region, including the warm-up. With
`cc -O3` on Linux the median of nine reads was 64.005 ms on PDF `3ecdd45`
and 44.112 ms on `39675ce`. These are full page reads, excluding cleanup.
On `c1290c3` the three run medians were 2.857, 28.799 and 14.171 ms.
The middle of those medians gives 4.52× versus baseline. The spread does
not establish a repeatable 10× gain. Separate full-raster checks vary both
axes and verify Multiply, zero opacity and an even-odd clip with a hole.

The same command also times a 1024 × 1024 red RGB image with a separate
8-bit diagonal opacity ramp over white. Every output pixel is checked for
red 255 and green and blue equal to 255 minus the input opacity. Each of
three batches has a warm-up and nine timed reads. Process CPU time separates
reader work from time waiting to be scheduled.

| PDF revision | Wall medians (ms) | Process CPU medians (ms) |
| --- | --- | --- |
| `eb5565e` | 12.618, 12.360, 11.554 | 12.618, 12.360, 11.538 |
| `4d5da02` | 2.079, 2.203, 2.153 | 2.079, 2.203, 2.152 |

The median wall time improved 5.74× on this input. Both revisions implement
soft masks. Earlier readers painted the image opaque and cannot supply an
equivalent baseline.

### Binary masks and RGB keys

`python3 tests/coverage/pdf/benchmark.py --compare bc80c12` compiles the
baseline reader from Git through stdin after checking header and table parity.
The 1024-square checkerboard uses either a green color key or a separate
one-bit image. Both must produce the same red and white pixels at every
coordinate. Six paired batches alternate execution order, each with one
warm-up and nine measured page reads. The table gives medians of the batch
medians in milliseconds on Linux, from `bc80c12` to `aceb25a`.

| Input | Wall before | Wall after | CPU before | CPU after | Faster pairs |
| --- | ---: | ---: | ---: | ---: | ---: |
| RGB color key | 15.090 | 4.424 | 14.880 | 4.303 | 6/6 |
| Explicit mask | 7.553 | 6.291 | 7.473 | 6.289 | 4/6 |

The color-key improvement was consistent. The explicit mask result varied
under contention. In separate nonalternating runs even the unchanged gray
control moved from 1.846 to 24.243 ms. The measurements include rendering
and allocation and do not establish a general reader speedup.

### Mixed indexed page

`python3 tests/coverage/pdf/benchmark.py --mixed --compare 9275c3e` alternates
six paired batches on the same generated PDF. Each batch warms up once and
times nine reads. The 1024-square page includes a Flate-compressed indexed
map with a stream palette, a 4-bit legend with reversed Decode, a grayscale
panel, a soft-masked scale over a vector rectangle and a searchable text
layer. The oracle checks dimensions, page count, text and all 1,048,576 RGB
pixels from coordinates independently of the palette and renderer.

Linux `cc -O3` medians of batch medians in milliseconds were as follows.

| Measurement | `9275c3e` | `21f432d` |
| --- | ---: | ---: |
| Page read, elapsed | 12.794 | 1.892 |
| Page read, process CPU | 12.791 | 1.891 |
| Exact checks, elapsed | 0.951 | 0.970 |
| Read plus checks, elapsed | 13.741 | 2.868 |

The optimized revision won all six pairs, with a 6.76× read speedup and
4.79× including checks. Combined medians use per-read totals. Timing excludes
PDF construction, compilation and cleanup. This synthetic workload emphasizes
large palette images. It does not establish 10× or predict general document
performance. This benchmark does not exercise ICC color transforms.

### Calibrated photograph

Run `python3 tests/coverage/pdf/benchmark.py --calibrated "$PHOTO" --compare a1f818d`
with a 768 × 512 RGB photograph, Pillow and Little CMS 2. The Linux run used
Elle Stone's 2016 apple orchard truck photograph (CC BY-SA 3.0 Unported) at
`/usr/share/gimp/3.0/help/sv/images/tutorials/tone-mapping/apple-orchard-truck-from-camera.jpg`.
Input SHA-256 was `4d456ec2069d1ef543489e0f503d2eaa6bb0b17654e2029928a0d8ffdb4341b3`.
The benchmark reads it locally and stores no photograph in Git.

Pillow decodes the source before timing. The generated PDF embeds Flate
samples in a D65 CalRGB photograph with sRGB primaries and gamma 2.2, plus
a D50 CalGray panel with gamma 1.8. Independent scalar transfer curves
predict all 589,824 pixels because the primary and inverse matrices cancel.
Expected RGB SHA-256 was `5aea8bc6ff34d9c7f8a5f84b228892845208be1a60edf90deb5eaedc5af928dd`.
The separate D50 RGB chart checks cross-channel adaptation and color keys.

Six alternating pairs, each with one warm-up and nine measured reads, gave
these medians of batch medians in milliseconds using `cc -O3` on Linux.

| Measurement | `a1f818d` | `f84af4c` |
| --- | ---: | ---: |
| Page read, elapsed | 52.995 | 6.535 |
| Page read, process CPU | 48.460 | 6.204 |
| Exact checks, elapsed | 1.524 | 0.856 |
| Read plus checks, elapsed | 54.368 | 7.608 |

All six pairs improved. Read time improved 8.11× and combined time 7.15×.
CPU and wall times differed under contention. Per-channel tables apply only
when other input components cannot change the rounded output. Coupled
matrices still use the full conversion. These results do not measure JPEG
decoding, ICC processing or general page speed.

### Lab color and linearized documents

`python3 tests/coverage/pdf/test_lab.py "$PDF"` checks the original
[PDF.js issue 2761 document](https://github.com/mozilla/pdf.js/blob/master/test/pdfs/issue2761.pdf)
by SHA-256. The test independently inflates the 298 × 302 index plane and
its palette, converts Lab through Little CMS and samples 1,724 exact interior
pixels at 72 dpi. It excludes the overprinted letter and clipped edges. It
makes no claim about embedded font fidelity or the second image. The reader
follows forward cross-reference links and rejects cycles. This check does
not exercise network range requests. The PDF stays outside the repository.

The synthetic cases verify Lab images, indexed bases, vector fills and
strokes, both branches of the inverse lightness curve, D50 and D65 whites,
explicit Decode and all four chroma bounds. Solid vector colors use Cairo's
high byte of a 16-bit component. Image components round to the nearest byte.
Nonzero Lab BlackPoint remains unsupported.

`python3 tests/coverage/pdf/benchmark.py --lab "$PDF" --compare c5247dc`
expands the same document's palette into a direct 8-bit Lab image, compresses
it with Flate and places it at native size on a generated page. The original
PDF uses indexed color and has a separate correctness check above. Every
read verifies all 89,996 RGB pixels against Little CMS reference values.
Six alternating pairs of nine reads after a warm-up gave these medians of
batch medians on Linux with `cc -O3`, in milliseconds.

| Measurement | `c5247dc` | `4acbeba` |
| --- | ---: | ---: |
| Page read, elapsed | 4.1085 | 0.1820 |
| Page read, process CPU | 4.0965 | 0.1820 |
| Exact checks, elapsed | 0.0630 | 0.0590 |
| Read plus checks, elapsed | 4.1700 | 0.2435 |

The reader improved 22.57× on this direct Lab diagram and 17.13× with checks.
Each pair exceeded 10×. The per-image cache compares all three input bytes
before reuse. It benefits repeated colors and excludes matte removal. These
results do not predict speedups for photographs, indexed images or entire
documents with unrelated content.

### Separation tint functions

The 11 additional page checks exercise all four Separation array positions,
Type 2 and Type 4 dispatch, domain and range clipping and filtered calculator
streams. Two-bit reference strips use exact thirds and fixed RGB expectations.

Run `python3 tests/coverage/pdf/test_separation.py "$PASS" "$FAIL"` with
`veraPDF test suite 6-2-4-4-t03-pass-a.pdf` and `veraPDF test suite 6-2-4-4-t03-fail-a.pdf`
from `veraPDF/veraPDF-corpus` revision `377728596647e40edf16003d68d620773ce96ec5`
under `PDF_A-2b/6.2 Graphics/6.2.4.4 Separation and DeviceN colour spaces`.
The check pins both files by hash. A hand-transcribed grid checks every pixel
of the 110 × 80 artwork on three pages, including the second document's
inconsistent same-name transforms. The three right rolls put the last slope
in the red channel. Cairo's 16-bit conversion gives `f16eb6` for 57% tint.
Poppler at 72 dpi gives `f16eb5` and matches both full-tint colors exactly.

`python3 tests/coverage/pdf/benchmark.py --separation --compare d384ffa`
changes the top 768 rows of the 1024 × 1024 mixed page to a Flate-compressed
8-bit spot map with a quadratic tint. The indexed legend, gray panel, soft
mask, rectangle and text remain. Both builds check every RGB pixel against
integer arithmetic, plus text, dimensions, annotation and page counts.
Six alternating pairs each used one warmup and nine timed reads per build.
Medians of batch medians on Linux were 19.619 → 1.917 ms wall (10.23×),
19.522 → 1.9165 ms CPU, and 20.763 → 3.1205 ms including verification (6.65×).
The unchanged `--mixed` indexed control measured 2.947 → 2.6385 ms wall
with overlapping timings. The spot result applies to this workload only.
All 4,469 focused result records matched the scalar reader exactly.

### Axial and radial gradients

The shading checks use pixel centers at quarter and three-quarter distances
and outside both endpoints. They vary the domain, extension flags, function,
color space and local bounds independently. A pending path drawn after `sh`
checks that clipping affects only the shading. Radial checks reverse the radii.

Ten Type 0 checks cover one-input linear interpolation, all eight sample
widths, malformed tables, domain clipping, encoding, decoding, range,
Flate compression and TIFF prediction. Fixed reference values come from
rational interpolation. An RGB table crosses byte boundaries at 12 bits,
and a narrow peak at one third checks that sample positions survive between
the regular color-conversion stops. Cubic interpolation is unverified.

`python3 tests/coverage/pdf/benchmark.py --gradient --compare 1a845be`
renders a 512 × 512 chart with 256 independently clipped and translated
bars sharing a compressed 257-entry color scale. Integer formulas check
every RGB pixel, and each run also verifies dimensions, page count, text
and annotations. A separate form fixture rebinds the color space while
sharing the same indirect shading object.

Six alternating Linux pairs with one warmup and nine timed reads per batch
measured 11.719 → 2.5455 ms median wall time (4.60×), 11.718 → 2.502 ms CPU
and 12.487 → 3.0545 ms including checks (4.09×). All 4,489 focused records
matched. These timings apply to the repeated-gradient chart only.

### Stream prediction

Flate tests compare decoded image pixels while varying row width, channels,
predictor and component depth. The packed strips exercise 1, 2 and 4 bits,
and a 16-bit carry is visible in two adjacent gray bytes. The predictor
geometry belongs to the compressed stream and can differ from the image.

`python3 tests/coverage/pdf/benchmark.py --bilevel --compare f466939`
reads a 2048 × 2048 Flate-compressed one-bit hatch with horizontal TIFF
differencing. Both builds check 4,194,304 pixels on every read against the
original diagonal bands. The baseline includes its own `dictionary.h`.
Six alternating pairs with one warmup and nine timed reads per batch gave
median wall times of 50.672 → 2.5685 ms (19.73×), CPU 50.593 → 2.5555 ms,
and 54.766 → 7.250 ms including verification (7.55×). All 4,494 focused
records matched at this milestone. The speedup is specific to an opaque,
pixel-aligned full-page scan. Odd-width tests cover partial final bytes.

LZW fixtures use explicit codes and independently specified width boundaries.
Both EarlyChange settings traverse 9 through 12 bits, clear the dictionary and
then reuse a phrase. Poppler `pdfimages` recovered all 2,052 source pixels for
each setting. Checks also exercise the next-code case, invalid references,
missing end markers, predictor geometry and a Form XObject with successive
Flate and LZW filters. Changing either array order prevents the red mark.

`filtered_page()` builds a PDF with three independent chains. RunLength
wraps the drawing commands, ASCII85 wraps the compressed page tree and
ASCIIHex wraps the cross-reference rows. Each carries an inner predicted
Flate stream. Poppler at 72 dpi matched all 9,600 reference pixels. The
checks alter one dictionary field at a time and rebuild byte offsets so
unrelated object positions remain correct. Controls distinguish an empty
page from a broken reference and test individual form and image lengths.

### Type 3 stitching

All six FunctionType3 fields have pixel checks. Vector marks test the lower
and upper endpoints and both sides of internal bounds. Packed image tints
test per-interval encoding, reversal, constant mappings and domain clipping.
Malformed counts, non-increasing bounds, incompatible children and a cycle
must leave the background untouched.

`python3 tests/coverage/pdf/test_stitching.py` compares native-resolution
pages with Poppler at 72 dpi. The third color starts at the second bound,
including the bound itself. At exactly 0.75 the local `pdftoppm` kept the
second color in one 16 × 24 swatch. The test reports those pixels separately
and requires the reader to select blue. At 0.749 and 0.751 both readers agree.

The comparison also draws three 240 × 32 axial gradients with joins at
20% and 70%, forward, reversed and through a reversed parent encoding.
Each reader pixel must match the analytic band color. Poppler blends the
two adjacent colors in one column per join. Across all six documents,
32,832 of 33,408 pixels matched exactly. The remaining 576 were the 384
swatch pixels above and 192 transition pixels. The focused suite checks
exact joins in both axial and radial shadings, including reversed domains.

`python3 tests/coverage/pdf/benchmark.py --stitching --compare 470079d`
measures a 512 × 512 axial shading with 256 constant intervals. The oracle
checks each two-pixel band by column, along with page metadata and text.
Six alternating pairs, each with one warmup and nine timed reads, gave
median batch times of 33.502 ms before and 0.144 ms after reducing each
solid interval from 65 stops to its two endpoints. Including pixel checks,
times were 33.714 ms and 0.361 ms. These results apply to discrete bands.
Sampled functions and varying ramps still need interior stops.

### Tiling and shading patterns

`python3 tests/coverage/pdf/test_patterns.py` runs 21 page checks and compares
colored and uncolored tiles at every pixel with both an analytical lattice
and MuPDF. It also checks recursive and over-budget cells and color restoration.

`python3 tests/coverage/pdf/test_patterns.py --compare 31bd3e7` reads Matplotlib's
`/usr/share/matplotlib/mpl-data/images/hand.pdf` (override with `--artwork`,
SHA-256 `86ca7090d63dd7928f0fb00c5a7550b3b2c53ceb65723d155222eeefa74c69b4`).
Its masked form paints a tile containing another form with a radial shading
pattern. At 512 × 512, mean absolute channel error against MuPDF fell from
147.93 to 1.17 out of 255. Median Linux page time rose from 0.661 to 2.027 ms
with the artwork rendered. Six alternating trials per revision each measure
nine reads after warmup. Every read is checked against that revision's full
probe raster outside the timer.

### Patch meshes

`python3 tests/coverage/pdf/test_mesh.py` also checks 22 Type 6 and Type 7
keys. Nineteen 256 × 256 pages cover bilinear colors, curved controls, an
isolated interior pole and all three shared-edge orientations. Across the
full rasters, channels differed by at most one level from the analytical
fields and three from MuPDF. Six continuous green ramps matched both exactly.
Additional checks cover folded surfaces, a collapsed edge at pixel centers,
zero-area patches, overlap order, clipping, truncated records and work limits.

`python3 tests/coverage/pdf/test_mesh.py --patches --compare 80ccbbd` times
512 × 512 pages and verifies each pixel separately. The old reader left patch
pages blank in 0.017–0.024 ms. Over six alternating batches, median reads took
2.041 ms for a curved Coons patch, 2.097 ms for a curved tensor patch, 2.091 ms
for the tensor patch painted through 16 clips and 3.163 ms for two joined Coons
patches. The lattice control went from 0.552 to 0.565 ms.

### Triangle meshes

`python3 tests/coverage/pdf/test_mesh.py` exercises 22 Type 4 and Type 5
shading keys through the page reader. It tests packed vertices, both reuse
flags, row layout, color functions, opacity, clipping, transforms, predictors
and malformed streams. Eighteen independent triangles and a 4 × 4 lattice
produced identical 384 × 384 pages. MuPDF agreed within three channel levels.
Four 512 × 512 pages matched the analytical RGB field exactly and differed
from MuPDF by at most one channel level.

`python3 tests/coverage/pdf/test_mesh.py --compare f0d7eac` verifies every
pixel outside the timer. That revision left the meshes blank and took 0.017 ms
for either single draw. In six alternating runs, the new reader took 0.548 ms
for free-form shading and 0.571 ms for a lattice. Before scanline interpolation,
the first working implementation took 2.645 and 2.662 ms respectively. Painting
16 clipped strips took 0.595 ms with a shared mesh and 5.964 ms with independent
streams producing the same pixels.

### Component function arrays

`ArrayOfFunctions/*` covers individual gray, RGB and CMYK functions in
axial and radial shadings. The probes include indirect arrays, sampled
values, separate stitching boundaries, descending domains and invalid
counts, references and output dimensions. The four fixed entries under
`ArrayOf4Functions` belong to graphics-state transfer functions.

`python3 tests/coverage/pdf/test_components.py` compares two 256 × 256
pages with Poppler. The red channel is quadratic, green has a sampled
plateau with knots at thirds and blue falls linearly. Both renderers must
agree with the formula within one byte level per channel at their sampling
positions. Splash uses integer coordinates and Cairo uses pixel centers.
The largest observed direct differences were 2 levels for the axial page
and 5 for the radial page.

`python3 tests/coverage/pdf/benchmark.py --components --compare 473e0eb`
checks every pixel of a 512 × 512 scale with three compressed 4,096-entry
lookup tables and 16 elevation bands. Six alternating pairs of nine timed
reads after warmup gave median batch times of 2.7935 ms and 0.091 ms
(30.7×). Including independent verification, medians were 3.100 ms and
0.4065 ms (7.6×). Matching 8-bit tables share one sorted grid. Only knots
inside a run that is flat in every component can be skipped. The component
test checks isolated red, green and blue spikes in both directions.

### Graphics-state transfer

`python3 tests/coverage/pdf/test_transfer.py` compares four independent
transfer arrays with Poppler. All 2,048 RGB swatch pixels agree. Splash's
separate gray output uses the fourth function. The reader outputs RGB and
checks that changing that entry leaves RGB unchanged. Each entry is also
replaced with a multi-output function to verify atomic rejection.

The image and cached shading fixtures check every byte against an integer
square, inversion and identity. Both image ramps differ from Splash by at
most two levels after squaring. Splash's untransferred image differs by at
most one level, and the transfer on its own input agrees within one level.
The focused suite covers `TR2` precedence, `Default`, `Identity`, sampled
streams, malformed arrays, strokes and graphics-state save and restore.

`python3 tests/coverage/pdf/benchmark.py --transfer --compare 1f9200c`
measures a 512 × 512 RGB image with independent horizontal, vertical and
diagonal ramps. The oracle checks all pixels, page dimensions, page count,
text and annotations. Across six alternating pairs of nine timed reads after
warmup, median batch times fell from 7.2605 ms to 0.3825 ms (19.0×) with
byte tables and fused RGB conversion. Including verification, the medians
were 7.544 ms and 0.652 ms (11.6×). A separate color-key test checks raw
sample masking and vector painting after the tables have been built.

### Alpha and luminosity soft masks

`python3 tests/coverage/pdf/test_soft_mask.py` checks all 40,960 pixels of
ten 128 × 32 pages against independently calculated band colors. Poppler
matched 40,256 pixels exactly. Its 704 differences were confined to the
three rectangle edges, with a maximum difference of 19 levels. The tests
cover alpha, luminosity, RGB primaries, backdrop, inverse and quadratic
mask transfer, simultaneous color transfer, strokes, images and shadings.
The suite also checks `None`, save/restore, transform changes after `gs`,
invalid groups and functions, sampled transfer and ignored alpha backdrop.

`python3 tests/coverage/pdf/benchmark.py --soft-mask --compare 605995a`
checks two 512 × 512 charts, each with 128 bars under a four-band mask and
quadratic transfer. The oracle derives bar height and coverage at every pixel.
Six alternating pairs of nine reads after warmup gave median batch times of
20.905 ms to 0.7865 ms for alpha (26.6×) and 21.5135 ms to 1.2785 ms for
luminosity (16.8×). Including verification the respective medians were
21.3765 ms to 1.275 ms and 21.9805 ms to 1.806 ms. The reader bounds each
fill's temporary surface to whole pixels and evaluates the transfer once per
possible coverage byte. A transformed curve with an even-odd hole checks
that bounding the surface preserves antialiasing and clipping.

### Transparency form groups

`python3 tests/coverage/pdf/test_groups.py` checks twelve 128 × 32 pages
against premultiplied color arithmetic. Each page draws overlapping red and
blue marks over green, varying isolation, knockout, Multiply and group opacity.
All 49,152 pixels agreed with the formula within one channel level. Poppler
Splash matched ordinary groups within two levels except at the two right
edges (up to 19 levels). On this build all six knockout cases rendered like
the corresponding ordinary group. The reader must match the independent
knockout formula even where Splash retains an earlier sibling's color.

`python3 tests/coverage/pdf/benchmark.py --groups --compare b42d7fc`
checks two 512 × 512 charts, each with 64 transparency forms containing
pairs of translucent Multiply bars. Six alternating pairs of nine timed
reads after warmup gave median batch times of 4.029 ms to 1.351 ms for
non-isolated groups (2.98×) and 3.1965 ms to 2.086 ms for isolated knockout
(1.53×). Both builds must match all 262,144 independently calculated pixels
per page. Eligible non-isolated groups paint directly into their backdrop.
Isolated knockout marks replace their predecessors in one pass.

Four additional analytical pages exercise image and shading knockout in
both isolation modes. A keyed image and an unextended shading must replace
only the same 32-pixel strip. All 16,384 pixels match exactly.

### Optional content

`python3 tests/coverage/pdf/test_layers.py` compares all 432,000 pixels
of 45 layer fixtures with independently specified black and white bands.
Poppler matched 431,840 pixels exactly and included one extra black column
on two enlarged one-pixel images. The test accepts only that exact edge
variation. The cases exercise registered groups, default states, ON and
OFF overrides, membership policies, visibility expressions, resource names,
nested marked content, forms, images, stencils and annotation appearances.
A text control also checks that hidden glyphs advance the text position
without painting or leaking into extracted text.

`python3 tests/coverage/pdf/benchmark.py --optional --compare c3be9d6`
checks 256 plan tiles in 32 rows with 16 layers per row. Every second row
has one disabled group. Six alternating pairs of nine reads after warmup
gave median batch times of 2.2465 ms before indexing and 0.1915 ms after
(11.7×). Including pixel verification, medians were 2.697 ms and 0.6245 ms.
`--optional-dense` doubles the tiles to 512. The linear scans exceeded the
reader work limit on that page. Indexed reads passed at 0.271 ms with the
same limit and all 262,144 pixels checked.

The layer test also checks 40 configuration pages against analytical bands
for 17 Arlington entries. These exercise intent intersection, View event
selection, group targeting and category recommendations, including Print
and Export states when explicitly selected by a View rule. The reader uses
rendered pixels per page point for zoom. Four renders of one document check
the inclusive minimum and exclusive maximum. Three additional pages check
ignored operands in membership policies and visibility expressions.

The configuration expectations follow [PDF Reference 1.7, section 4.10](https://opensource.adobe.com/dc-acrobat-sdk-docs/pdfstandards/pdfreference1.7old.pdf#page=382).
Poppler did not apply the automatic rules in these fixtures. Ghostscript
with `-dPrinted=false` matched five of six explicit View comparisons exactly.
It kept one 40-pixel band hidden when ViewState ON overrode an initial OFF.
The test checks that specific difference separately. Six additional checks exercise 16 language and identity pages with and
without explicit viewer attributes. They check all pixels for exact and partial
language matches, preferred variants, three user identification types, arrays
of names and UTF-16 text. The ZX client also combines both categories on a
hidden text layer and checks that attributes do not leak between reads.

`--optional-dense --compare 556e1b7` gave median batch times of 0.2845 ms
before and 0.2805 ms after across six alternating pairs. `--optional-usage`
starts all 512 groups disabled and applies View and Zoom to the indexed
groups. The same 262,144 pixels passed at a median of 0.791 ms.

[PDF 1.7, pp. 385–386](https://opensource.adobe.com/dc-acrobat-sdk-docs/pdfstandards/pdfreference1.7old.pdf#page=385)
applies the initial OFF list before viewer adjustments. Two controls hold
ViewState ON fixed and toggle only the View rule. The band appears only
with that rule. The six Ghostscript 10.05.1 comparisons above differ in
3,200 of 57,600 pixels because its screen output retains the initial OFF.

Ten pages combine annotation and appearance form visibility for direct and
named normal appearances. Each object can independently hide the mark.
The form references either a group or an AllOn membership dictionary.
The reader matched 96,000 of 96,000 analytical pixels, correcting 12,800
pixels across four pages. Ghostscript matched 89,600 pixels, painting two
hidden annotations. Poppler 25.03.0 matched 83,200 pixels, painting four
hidden forms. Each reference's full raster is checked separately.

Against `9433686`, six alternating pairs gave median read times of 0.319
and 0.292 ms for `--optional-dense`, and 0.430 and 0.4235 ms for
`--optional-usage` before and after the appearance change. Both verified
all 262,144 pixels per read.

The appearance geometry checks follow [PDF 1.7, algorithm 8.1](https://opensource.adobe.com/dc-acrobat-sdk-docs/pdfstandards/pdfreference1.7old.pdf#page=612).
Translation, scaling, reflection and quarter turns matched the analytical
rectangles in all 48,000 pixels for Ziran, Poppler and Ghostscript. On the
sheared form, 160 pixels along the sloping edges are excluded. Ziran and
Ghostscript matched all 9,440 remaining pixels. Splash shaded 27 pixels on
the scanline below the lower edge. The test checks those values separately.
