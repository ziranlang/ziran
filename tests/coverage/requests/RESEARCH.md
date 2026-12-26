# Requests 2.32.3 compatibility work

## Requests and urllib.parse member coverage

The 282-name inventory includes 66 members of the URL result classes, 81
exception and warning members, and 17 members of `NullHandler` in addition to
the original 118 probes. The reference runs Requests 2.32.3 (Apache-2.0) and
CPython 3.13.5 (PSF License Version 2), including `urllib.parse`, `logging`
and inherited `OSError` behavior. No upstream implementation was imported.

The existing C99 URL adapter uses `text/uri.h` for URI boundaries. The result
objects reuse Python's `py_equal.h` for tuple searches, `py_case.h` for hostname
case conversion and the adapter's ASCII conversion for byte fields. Credentials
split at the final `@`. The port getter defers validation until access. Requests
uses its exception factory for HTTP and preparation errors, and the existing
callable and property APIs for notes, byte counts, formatters and filters.
No host logging library, network service or additional dependency is needed.

The C probes pass arguments into protected calls with `functools.partial`.
The JSON lone-surrogate case checks length and exact code points in Python
and escaped JSON in Lua. Direct Python equality to a lone-surrogate literal
remains a separate language issue. The logging cases cover `handleError` with
error reporting disabled and `with_traceback` is exercised with `None`.
They do not establish active traceback reporting or a full logging subsystem.

Run `npm run coverage:requests -- --output /tmp/requests-coverage.json`.
The older measurements below describe earlier versions of the inventory.

## Current slice/MIME cohort and package verification

Python `d9bea7f1c5d0f965b8418e2726dc16824b09a5a1` descends from the
slice implementation and final MIME/wide-BLAKE2 cohort; its last change only
updates measured slice documentation. The leaf manifests are pushed as
compression `21f0b273167015d888cd75a6b32d41c081cbe3b1`, regex
`2378abb7b7bf3310e53c3457f55d05f3c7c5dfca` and urllib
`446ab613b52f021f6ba6cef871d1354757a0c90d`. Requests
`a90763ab693b7b3d2b8449a94b6ae769447e0660` and NumPy
`acb90a25c6f6acc2420c838db3868ee23cfc8316` contain the focused response,
attribute-mutation and index-expression changes described below. All are
pushed, CI not checked yet. Anonymous API access for both adapter repositories
is verified in `ad735b3985d86f69a1dd27d2a64a5ba8db7c`.

Managed `b741294b82db10a703b519eaeb4fc9854b63` verifies formatting and
builds/verifies the exact forward compression, regex, urllib, Requests and
NumPy package graph. It records unchanged inputs, 7.727 seconds and maximum
child RSS 158,656 KiB at
`/var/tmp/harmony/ziran-current-package-light.030frae_`. Adapter builds precede
their commits and explicitly record dirty package/toolchain state. After those
commits, `26761c00f6bc292c0ac78c789a6575ebd3d8` rebuilds/verifies committed
Requests and both NumPy entries at
`/var/tmp/harmony/ziran-current-package-light.26hf_gx6`: unchanged inputs,
2.315 seconds, maximum child RSS 58,848 KiB. Package trees are clean, while
toolchain warnings remain explicit.
`afc5550858193d2c382f304235dff65cc3cf` checks all 13 Python/Requests/NumPy
C interfaces against the standard generated declarations and rebuilds/verifies
the committed Python package: ten entries and 22 files at
`/var/tmp/harmony/ziran-current-package-light.6o_tqs9f`. Inputs are unchanged.
The interface check takes 1.651 seconds and 119,916 KiB maximum child RSS;
Python package verification takes 1.031 seconds. The permitted light checks
use the actual current copied compiler, with the standard package/declaration
logic and only launcher Make dispatch bypassed. Toolchain dirty warnings stay
explicit. No package is published and no release, deployment or installation
is performed. Full 743/327 regressions and the current joint core gate remain
pending; earlier full 705/307 results are not relabeled.

## Joint core gate and Python BLAKE2 follow-up

The saved joint command `a270592a7aeb632a76b9bc102eb219561373`
is now read directly: terminal zero, all **nine** existing output, work and
matched-CPU timing budgets pass. Statistics uses **944 interpreted calls**
and 6.56 ms. The before/after inventory retains all **1391** recorded inputs
unchanged. This run used SDK `733243bc535882c2b69c16a0f57c74bf4400c277`,
Python `bae6442` with explicitly dirty BLAKE2 sources, compiler
`75b7bf9c2160ed32d21cadc6667bc852c56894e562c907691faed47669e9bebe`
and runner `ece7caf0aa2a71c5e336919c0678c2683de3e21611ad40c1fdd69a4c1fca5065`.
It closes the previously pending joint gate at that source snapshot; it is
not a later adapter-suite recapture.

The saved Python matrix command `8660afb47891b9ffa4805230797bcaaebd72`
also finishes successfully: **420** entry/frontend cells and six complete
70-entry programs. The Python owner subsequently pushes
`3288316ae21c96b0625a9607e5989179ed8e701c`, whose manifest now pins
Math `6f61ff1aa1e54b22f4adefb949b83ec6c343a2f8` and crypto
`bab3b00472583fbcd6510ad3d6d8fc99790ae0e2`; this resolves the earlier
Python Math metadata edge. The five caller forward cohort is checked from
the leaves: `8b678e8d3ebb61fb96cde314e60a75a50746` builds and verifies
compression, regex and urllib with these peers. Their manifest-only commits
`0c67b07c84b9af9345232414052a9351e0ec6e76`,
`597fdb23179f9fec0f14c5c356b138d4a7cd1b2b` and
`3a6e7e277fc2cc9b65bf7177f2a76e62650c10e9` are pushed, CI not checked yet.
Dirty package/toolchain warnings remain explicit. Corrected portable command
`03c09107c2d91797e7c3d60fe1d1bca21ddf` builds/verifies Requests and both
NumPy entries in `/tmp/ziran-python328-adapter-light.K19dWT82` and
`/tmp/ziran-python328-adapter-light.H3K5d1hI`. The original queued command
`76e36e9f0206c7006d6a9ce18bc7e9cc7142` is deliberately stopped before
acquiring its lock (terminal 143), checked before replacement. First light
attempt `3cbd7dad1fea9fcfde9280a4b5b4f0dfe6f8` fails before building an entry
because the compiler binary path makes the package tool infer the wrong SDK
root. The corrected command uses the canonical driver. Requests metadata
`a2270d99639ed086fd930dbf2ff2e85f1699af9f` is pushed, CI not checked yet.
This precedes the later uncommitted lazy-iterator source. No publication,
deployment or installation is performed.

The inventory remains 118 public names, including the selected `urllib.parse`
surface. Exercising a name is not proof that all its arguments, states, nested
names or transport options work. No ABI compatibility is claimed.

## Source license metadata correction

The Requests inventory previously applied its Apache-2.0 label to both
Requests and `urllib.parse`. The pinned CPython 3.13.5
[`LICENSE`](https://github.com/python/cpython/blob/v3.13.5/LICENSE) and
[`Lib/urllib/parse.py`](https://github.com/python/cpython/blob/v3.13.5/Lib/urllib/parse.py)
identify the Python source under the Python Software Foundation License
Version 2. A per-module license override in the existing inventory generator
corrects this metadata. Managed regeneration
`4ed1085853bda7f1e4d8541cc1df31403bc5` proves that only the
`urllib.parse` license field changes: all **118** feature records, exclusions,
versions, source URLs and source digests remain identical. This adds no passing
behavior and imports no implementation source.

## Shared exception-factory recheck

Python revision `e600ed3d21dcaa1865b2ecfe1bac7dab22c0b80d` adds
user exception-subclass setup. Its owner compares six fixtures with CPython
on ZX, portable JavaScript and native execution and passes 12 frontend cells
in corrected job `5ca75c893a97c862f182a8a577e540fb6766`.

Managed `39f3f0fc5b7f47b864b18f25579a7f0bac53` builds and verifies the
forward Requests/NumPy packages, then passes **307/307 Requests comparisons
on all seven paths** and all 705 NumPy comparisons. Every previous case ID is
retained. The fixed Requests inventory remains **118 names, 118 exercised**.
`/tmp/ziran-requests307-factory-final.json` records
`2026-12-16T19:25:43.588Z`, SDK base
`abd74e54fc0907f1656cce12370a36eef8c990e8`, capture
`cb108499ba74b1db2185d7baeb2a60e02280fcb9a26a7e317a5d1bf5f17eea84`
and frozen imports
`39901f4aa247a31795a556c33fb1af66661e65f7b1a8dcd28ba0027b2e147aac`.
All three stability flags are true. Dirty-source provenance remains explicit.

The command's consumer tail stops because the separate `_blake2` draft
changes the Python example inventory. No later consumer or core gate pass is
inferred. A separately reported statistics work-budget regression from eager
exception setup is assigned to the Python owner; its correction must preserve
the existing budget. The earlier core pass below predates this factory change.
Requests argument, streaming and transport gaps remain open.

The registry-only Python repair
`bae6442f5e3ae26fbbf2efd536fd6b15148f782d` passes targeted job
`2a8ea18086e1aaa9192e78219a639b774bff`: **944 interpreted calls**
within the unchanged 955-call statistics limit, its original timing gate and
all **18** exception/class comparisons against CPython on ZX, portable
JavaScript and native execution. The five caller manifests select this
verified repair. The full core gate and exact newer math/text peer closure
remain pending; this targeted result does not recapture the Requests suite.

The previously interrupted consumer tail is resumed separately in
`8847000bb342876bd62930c0794a2d41eba8`. All **48 affected cells**
pass on Python, TypeScript, JavaScript, Lua, C99 and Java, including Requests
and its helper consumers. Evidence is
`/tmp/ziran-removals-factory-consumers/results.json`; the complete 70-entry
matrix remains owned and refreshed by the Python coordinator.

Final Requests staged package command
`2e2e8f03c8579a29796605707e8352cc12b8` builds and verifies the selected
Python `bae6442`, urllib `03d3db9745a4cc08ca66c8ec22e1fc9e9345ec2e`,
HTTP `0dc5d87cd51ba4b236b2480051e38099c4c13eba`, JSON
`5bc4e9fa72192e856b294677035b1f18ed32f784` and Text `a1cb6e0` peers.
Requests metadata commit `27416becf250a4f9a9263d3818bbe5553e0a47f6`
and the urllib revision are pushed, CI not checked yet. Dirty toolchain and
Python warnings remain explicit. These package checks do not recapture or
relabel the earlier 307-case frozen report. The joint full core gate is still
pending. Python's retained Math manifest pin also awaits its owner's next
verified cohort, so complete transitive pin closure is not claimed.

## Previous Python helper and peer closure recheck

The parent-owned Python argument/header separation and exception/iterator
fixes are pinned at `3e8149422b0b62524bd59f37b3bca4bead43be1f`.
The unchanged **307 Requests cases pass on all seven required paths** in
managed `701554aabe9cd6b14f56072e0064d56d2307`: Python ZX/native,
TypeScript, JavaScript, Java, Lua and C99. The inventory stays **118 names,
118 exercised and zero untested**; argument/transport edge gaps below remain.
`/tmp/ziran-requests307-header-final.json` records
`2026-12-16T18:40:55.442Z`, SDK base
`376de6d0df7fb7935245013e7a72c12544fec416`, capture
`2e0909217b4ea6e302f6258d54b2cc3b18ac6dd821965eac22bfe4c302d92b31`
and frozen imports
`042f3755595a92aacee0a6be3f82e8e1bd002073dbb6394de2639825a164619b`.
Capture, artifacts and imports are stable. Dirty-source provenance remains
explicit; this is neither a clean publication nor a binary-compatibility claim.

The 48 affected example cells in
`31f4eb1f9a52844549cd562a5280f5fe5532` all pass. Staged urllib/re
packages pass in `1c93726d59524478bee3c31626d5f10b0f7b`.
The first Requests package attempt,
`6e3976728c7bd9ac4cd2090df546418586ed`, correctly rejects its stale HTTP
pin instead of selecting another peer. Coordination with the distribution
owner produces forward manifest-only files/HTTP/Zip revisions for the current
SDK byte/text peers; independent Breeze locks retain their own tested commits.
The SDK pins are committed in parent checkpoint `376de6d0`.

Corrected staged Requests and compression package builds and verification
pass in `6c89d222ad96864c01b199787ab22b1b9429`, selecting forward HTTP
`6f8dd554d954` and Zip `1054a8ed815c`. The Requests manifest is committed
at `3b83a70e059e`, compression at `65f223f618ce`, urllib at
`60a0d5bbc2bd` and regex at `7522b15ebc5e`; all four are pushed, CI not
checked yet. These are dependency-only revisions of the tested bodies.
Package/toolchain dirty-state warnings remain explicit; no publication,
release or installation occurred. Complete Python example report generation
`506e9472399ef9c6d7b23f3e41bffa10d303` accepts 408 frontend cells and
six aggregate entry points, with the affected cells above refreshed.

The saved parent core gate `8085dd880a8fd51a9a088089c73d6619a45a`
was read and passes all nine workloads with unchanged output, work and timing
budgets. This follows the earlier explicit failures below; no failed receipt
is reclassified or budget widened.

## Research and reuse

### Original streaming gap and retained failing evidence

Tagged Apache-2.0
[`models.py`](https://github.com/psf/requests/blob/v2.32.3/src/requests/models.py)
and [`utils.py`](https://github.com/psf/requests/blob/v2.32.3/src/requests/utils.py)
distinguish cached slicing from a lazy raw reader. Cached zero/negative chunk
sizes select the whole body, while non-integer sizes raise `TypeError` before
iteration. The current C99 adapter eagerly reads `content` and rejects
zero/negative sizes; neither iterator lifetime nor validation timing matches
those rules. Pinned reference command
`5c347599bc30f88ebed09816130db37b21d7` confirms whole cached bodies
for None/zero/negative sizes and booleans' integer behavior; float/string
sizes raise `TypeError`. It also observes split UTF-8 replacement, deferred
raw reads, consumed-state timing and reuse failure. The receipt at
`/tmp/ziran-requests-stream-reference.txt` contains reference observations
only and adds no ZX passing credit. Reuse the existing shared Python iterator
protocol and
`bytes/utf8.h`'s bounded incomplete-prefix state for streaming UTF-8 decoding;
keep response selection, error mapping and consumed-state transitions in
Requests. No upstream implementation text has been imported for this research.

Actual ZX repro `3047aa6a08da1b6f03a5d057fb499aa5da24` stops with an
uncaught error at the first malformed UTF-8 chunking case. Before that stop,
its 15 output lines show incorrect cached zero/negative/bool rejection,
acceptance of an integral float and a `ValueError` for a string size. The
reference has 26 lines at `/tmp/ziran-requests-streaming-reference.txt`; actual
partial output is `/tmp/ziran-requests-streaming-zx.txt`. No later lazy-read
observation is reached and no streaming pass is credited.

### Lazy chunk implementation: Linux ZX regression retains a float failure

The working adapter now returns a stateful iterator, defers raw `read` or
`stream` calls until advancement, marks consumption on raw EOF and rejects a
second consumed stream. Cached slicing accepts zero/negative/boolean sizes.
UTF-8 replacement and bounded pending bytes reuse `bytes/utf8.h`; ASCII and
Latin-1 reuse `bytes/encoding.h`. Requests owns codec aliases, response state
and errors. No new core algorithm, upstream source copy or frontend case is
introduced. Package/format command `d8cc6e1c7613e8f7e87161d77de14dcc8981`
builds and verifies this body at `/tmp/ziran-requests-lazy-package.zWelNCt1`.
This is an artifact check, not a behavior pass; dirty Python/toolchain and
package warnings remain explicit.

Fourteen new cases cover cached slicing, split/malformed UTF-8, iterator
identity, repeated exhaustion, empty data and string size validation. The
existing `Response-iter_content` case retains its ID and complete three-chunk
observation, advancing the iterator through the shared protocol. All 307
existing IDs and the fixed 118-name inventory remain. The six portable frontend
checks below pass; Python native and the complete suite remain pending. No
321-case pass or full streaming claim is made.
The original 26-line `streaming.py` repro remains unchanged, including its
integral-float validation gap.

The original queued `95bf0f6b62e1f19f5b4eef8ca750d4c8823d` is confirmed
unadmitted, cancelled exactly in `5c503ca70672c24b659d8631511e638811c7`
and read at terminal 143 before the approved light-lane replacement.
`4d8908225aaaa2dfbeb3dcec4d454380e283` compiles the fixture but its copied
runner cannot load the HTTP provider relative to its new location, before any
ZX observations. After copying the actual current HTTP/modules providers,
`529c7843122f830d8d9bb94a9d03cd608c71` runs that same image and reaches
every observation. All 24 recorded source/provider/binary inputs remain
unchanged. Exact comparison fails **only** because `chunk_size=1.0` is
accepted as integer 1; all other original lines match, including cached
zero/negative/boolean sizing, malformed UTF-8, deferred reads, read counts,
consumed state and stream reuse failure. Preserve the failure and complete
27-line actual output at `/tmp/ziran-requests-stream-light.t0sxfc70`; this is
not a full fixture pass. The compile phase takes 0.493 seconds with maximum
child RSS 35,780 KiB; the corrected runner/comparison phase takes 0.038
seconds with maximum child RSS 26,096 KiB.

The Python owner confirms the same numeric provenance gap in BLAKE2. No
Requests-specific compiler branch or value-based float heuristic is added.
Broader codecs, raw stream error mapping, iterator closure,
`iter_lines` and actual transport streaming remain open. Content joining is
implemented and measured separately below.

Focused light command `586024f5f49e2905a091511f5cadb9bb47d1` measures
14/14 on Python, TypeScript, JavaScript, C99 and Java ZX, but 13/14 on Lua.
An explicit first `nil` followed by `true` reaches the shared adapter as an
undefined slot; argument extraction incorrectly chooses the default size 1.
The adapter now uses the preserved argument-list arity to retain explicit
`None`, without a frontend branch. Corrected command
`0ec52da9fe234d7403e9bd0401de6a6da573` passes **14/14 on all six
portable frontends**, with unchanged inputs. Evidence is
`/tmp/ziran-compat-six-zx-light.nKDSbq/requests`; the complete two-library light
phase takes 6.202 seconds, maximum child RSS 177,400 KiB. Its terminal status
is nonzero because of separate NumPy test-recipe errors, preserved in that
report and subsequently corrected. This does not supersede the original
streaming fixture's integral-float failure or establish native behavior.

### Content joins the existing lazy iterator

The tagged Apache-2.0
[`models.py` content property](https://github.com/psf/requests/blob/v2.32.3/src/requests/models.py)
exhausts `iter_content(10240)` and caches the joined bytes. The old adapter
instead called `raw.read()` once. Local research finds a suitable existing
BSD-3-Clause C99 byte join in `bytes/buffer.c`, `zx_buffer_concat`. It joins
byte views without a host dependency; the Node Buffer wrapper adds a prototype
to the resulting byte array but preserves the bytes. Requests now calls that
existing primitive. It keeps chunk collection, response state and cache policy
in its adapter, without adding another copy loop or changing shared paths.

Managed `6f644350f5522a9889cd2a40ebe2a3246f65` passes **19 exact
CPython/Linux ZX observations** in `content_stream.py`: multiple raw chunks,
empty EOF, high bytes and NUL, exact 10240-byte read requests, identity on
cached reads, cached chunk reuse, partially consumed content, an earlier
cursor's EOF, a consumed-response error and absent raw/status-zero behavior.
All recorded inputs are unchanged. Receipt
`/var/tmp/harmony/ziran-requests-content-light.eye5h_8y` records 0.435
seconds and maximum child RSS 38,616 KiB. This is a focused Python/Linux ZX
comparison. Native, Chromium, other frontend raw-reader construction and
malformed nonbyte chunks remain unverified for this change.

### Focused seven-path result and response connection release

Directly read `179cd1c442d4322525a6df54f4235f4e21dc` passes all **15**
focused chunk cases on the six ZX frontends and Python native. Receipt
`/tmp/ziran-requests-stream-focused.eIPy08/focused.json` records capture
`bb5f0b265e221f39fd206c0f323c54c0031ff7188f27da4b4c0c828d77fe41b2`
and frozen imports
`7951ed1795cb9cb79e4c2e0d1a9409f1c71b8b9d70bc78958be97d8d0bb58010`.
All three stability flags are true. The prior `72190f87...` capture failure
is preserved in the NumPy record. This is not a new complete Requests score,
and the integral-float failure in `streaming.py` remains required open work.

The same tagged Apache-2.0 `models.py` defines `close` as closing only an
unconsumed raw response, then calling an available `release_conn`. It does
not mark content consumed. Local C99 `resp_close` instead always closes raw,
never releases the connection and mutates that flag. Baseline
`157db5016aceefdeff41bff1cc5c7893ab72` preserves these mismatches across
26 observations, with unchanged inputs. No portable algorithm is missing:
reuse the existing shared value invocation and exception primitives. Raw
connection operations remain host callbacks; ordering, cache state and
exception propagation belong only in the Requests adapter. No upstream code
or new dependency implementation is copied.

Scratch candidate `88ed52d9eec33230aee2f0af6a2518287961` matches all 26
observations. First six-frontend attempt `0052388...` stops before testing
because a temporary resource wrapper is missing; `a896112...` then exposes
an incorrect reference alias before observations. Corrected `25e922f...`
passes six cases on all six portable frontends. These scratch checks precede
the canonical fix and are not credited as canonical-source verification.

Canonical command `b9da92d62189978f888034de48eae5304f47` formats the
owned files, matches all **26** `close.py` observations against CPython on
Linux ZX, and passes **6/6** equivalent cases on all six portable frontends.
It checks repeated closes, both consumed states, absent/None release callbacks,
close errors, release errors, missing close and cache preservation. The exact
error/order observations are Python-only; the six frontend cases measure call
counts, return values and preserved state. All recorded inputs remain unchanged.
Receipts are `/var/tmp/harmony/ziran-requests-close-light._8my_j26` (0.439
seconds, maximum child RSS 39,072 KiB) and
`/tmp/ziran-requests-close-six-light.YL7FKu` (2.126 seconds, 174,772 KiB).
The existing 321 cases remain, with six additive cases for the same public
`Response.close` member, for an intended 327-case regression. The inventory
remains 118. Complete close argument validation, transport lifetime, context
methods, native/browser close checks and the full regression remain open.

### Browser probe output contract

The browser harness must preserve the runtime's `line` versus `stream` output
contract, as `tests/coverage/portable.ts` already does. Joining every callback
with a newline inserts blank lines into fragmented C99 `printf` output.
Corrected job `a1116bea1a5bb08dd3891a6eba7f8c6eef1e` compares all ten
portable delete-property observations and 36 saved NumPy builtin observations
exactly in Chromium and passes pinned formatting. SDK
`8a12da60d6e223b22a34ef37c5f5f31b958e5c61` changes only that harness;
it is pushed, CI not checked yet. The original primitive command's failed
browser receipt remains unchanged; no output normalization is added.

### Existing implementation reuse

Examined the current C99 adapter (`modules/requests/{requests.c,models.h,
session.h,response.h}`), `http/{client.c,request.h,protocol.c,validation.h}`,
`bytes/{ziran_bytes.h,binary.h,percent.h,utf8.h}`, `text/{uri.h,encoding.h}` and
the `python-urllib` adapter before implementing.

| Source | License and portability | Decision |
| --- | --- | --- |
| [Requests v2.32.3](https://github.com/psf/requests/tree/v2.32.3/src/requests) | Apache-2.0; Python implementation, not standalone C99 | Semantic reference for preparation, response properties, session merging, errors and redirects. Match the upstream positional argument layout across frontends. |
| [urllib3 2.3.0 fields](https://github.com/urllib3/urllib3/blob/2.3.0/src/urllib3/fields.py) and [filepost](https://github.com/urllib3/urllib3/blob/2.3.0/src/urllib3/filepost.py) | MIT; Python implementation | Reference bytes for multipart formatting, CR/LF/quote escaping, field order and opaque binary payloads. No Python code copied into the C implementation. |
| [curl MIME](https://github.com/curl/curl/blob/master/lib/mime.c) | [curl license](https://curl.se/docs/copyright.html), permissive with retained notice; C tied to curl internals, allocation, callbacks and platform configuration | Keep libcurl as the native transport. Its MIME implementation cannot run as a portable ZX primitive without extracting curl internals. Implement the small generic byte writer in the HTTP module, with Requests normalization in the adapter. |
| Existing Ziran URI, byte, text and HTTP modules | BSD-3-Clause; C99/ZX implementations with explicit transport providers | Reuse URI splitting/joining/quoting, UTF-8, base64 groups and transport validation. Do not duplicate these in Requests or in a frontend. |
| [Emscripten Asyncify](https://emscripten.org/docs/porting/asyncify.html) and [runtime API](https://emscripten.org/docs/api_reference/preamble.js.html) | MIT/NCSA; browser Wasm toolchain API, not a portable HTTP implementation | Use the documented suspension API only in the selected web C provider bridge. Reuse the existing host suspension frames in JavaScript. No upstream source copied, no call replay. |

No new third-party C source has been imported. `modules/http/multipart.h` has no
Requests, Python, UI or platform dependency. The adapter chooses filenames,
normalizes tuples and file objects, omits `None` fields and maps errors.

The status alias table is API data captured from pinned Requests 2.32.3:
68 status entries and 126 source aliases, with uppercase forms except aliases
starting with `\\` or `/`, and the upstream collision order. Its Apache-2.0 license is retained as
`modules/requests/REQUESTS-LICENSE.txt`; the package declares both licenses.

The existing `bytes/utf8.h` owns streaming UTF-8 replacement. ASCII and Latin-1
decoding has been extracted from `python-codecs/codecs.c` into neutral
`bytes/encoding.h`. Both Python codecs and Requests use it; encoding aliases,
exception choice and response state remain in their adapters.

## Measured milestones

- Final coordinated command `7353895339d9dc0d44afd5d1d54104878919`
  passes **307/307** on every required backend: Python ZX/native, TypeScript,
  JavaScript, Java, Lua and C99. All 118 names remain exercised, with zero
  failing or unresolved comparisons. `/tmp/ziran-requests307-json-v7.json`
  records validated capture, stable artifacts and stable frozen imports.
  Capture time is `2026-12-16T18:11:44.787Z`, SDK base
  `0a44ab20e052e5dfeed7efa5ac061cbd870e9309`; capture SHA-256
  `7f62aa7ffeb8be8f9783a16403ffc1ac33513ec38d95b821bd28eed9199a02aa`,
  frozen imports `a4e1acc494859eb7a1db6df4aca59cefe7d56872437297e773db7ac1c0897bfe`.
  This verifies the retained JSON callback/error/UTF-16 observations after
  the earlier failures below; it does not establish complete Requests parity.
- Local managed `9666b1c6f390e24d6a0b6872bd704cbf304c` verifies staged
  Requests and NumPy packages and **48 affected consumer cells**: `_json`,
  `requests`, `urllib.parse`, `re`, `zlib`, `gzip`, `numpy` and `numpy.linalg`
  on Python, TypeScript, JavaScript, Lua, C99 and Java. These are representative
  examples, separate from the 307-case Requests comparison. Dirty toolchain,
  package and peer warnings remain in the receipts; publication is refused.
- Managed `a68ad3f9f09d26957d58639460e4876334a9` passes the reader's
  reserved-key cases on six frontends, **41 JSON error observations** against
  CPython on Linux ZX and Chromium, and **65 callback observations** on those
  same two hosts. Error cases now include the EOF Unicode-escape diagnostics.
  The two host comparisons reuse each compiled Python image; they establish
  the recorded observations, not complete callback or error compatibility.
- JSON callbacks reuse the neutral `ziran/json` reader, its existing grammar
  helpers and rope-backed UTF-16 string decoder. Reviewed CPython 3.13.5
  `Lib/json/decoder.py`, `Modules/_json.c`,
  [object.c](https://github.com/python/cpython/blob/v3.13.5/Objects/object.c)
  and [typeobject.c](https://github.com/python/cpython/blob/v3.13.5/Objects/typeobject.c)
  for callback selection, truth conversion and error precedence. These PSF
  sources depend on Python object slots/refcounts; no source was imported.
  The JSON module's research compares MIT jsmn and yyjson alternatives and
  explains retaining the existing BSD-3-Clause, C99/ZX UTF-16 scanner.
  Requests owns keywords, ordered tuple/dict hook arguments, nonfinite defaults,
  custom decoder construction and Requests exception wrapping. Python owns
  shared truth conversion and codepoint/line/column diagnostics. The same truth
  helper serves `_json.scanstring`; the same error helper serves `json.loads`.
- Focused callback command `2b7d141a3c87fc1f2916260e590dcfd5482e` passes
  **65 observations** against CPython on Linux ZX and Chromium, using one
  Python image, SHA-256
  `a95703c6c0e6b4c17f90e9f0b207884ee4930fd8b7514a5705ef67b7eec3a244`.
  This checks raw number spellings, duplicate pairs and hook precedence,
  nested tuple/dict/custom-class values, callback identity/aliases/cycles,
  callback effects before later grammar errors, custom callable instances,
  decoder kwargs, signed zero, nonfinite values, truth conversion order and
  failures, BOM precedence and callback-thrown JSON errors. It is Python
  frontend evidence on two hosts, not a six-frontend callback claim.
- The first completed expanded run,
  `2a4a1bb5b3c794e2d3b3e310b3fabfe124ee`, records **0/307 aggregate** in
  `/tmp/ziran-requests-json-hooks-all7-v4.json`. Python ZX/native, TypeScript,
  JavaScript and C99 each match 305/307; Java and Lua abort their batches.
  Capture and frozen imports are stable. The two observed mismatches are a
  reserved `__proto__` key lost in the default shared reader and CPython's
  Unicode-escape diagnostic at EOF immediately after four digits. Java's
  probe translator normalized `0.0` to integral `0`, changing a NaN fixture
  to integer division; this run alone establishes no Java runtime arithmetic
  defect. The Lua keyword fixture dropped an explicit `None` in a table
  literal. All 118 inventory names and all previous cases remain retained.
  Corrections require fresh measurement; these failures are not passing credit.
- Managed `7b92bd51922765dd3c0b103403ff4b0f5488` records a stable follow-up
  capture in `/tmp/ziran-requests307-json-v6.json`: Python ZX/native,
  TypeScript, JavaScript, Java and C99 each pass 307/307. Lua still aborts
  its batch, leaving the aggregate at 0/307. An explicitly present Lua nil
  keyword became an own undefined-valued property, which the adapter had
  mistaken for an absent `strict` option. The adapter now checks presence.
  Focused `078238aaa2891278566d4c415fceeb69c4c6` verifies that correction
  before exposing a separate generic Lua serializer assumption about record
  length. The coordinator owns that harness correction.
- Lua byte strings replace lone UTF-16 surrogates when exposing UTF-8 bytes.
  The new fixture's WTF-8 byte comparison was therefore invalid. Managed
  `aed237f06554bc2b5296a57044a7125a5c0f` inspects the original value through
  the existing generic C value facade: length 2 and code units 55296, 120.
  The fixture now asserts those exact units without changing the expected
  decoded value or the inventory. A fresh full capture remains required.
- Two earlier expanded attempts stopped in the CPython reference because a new
  fixture incorrectly classified an escaped lone surrogate as invalid, then
  tried to print the valid surrogate through UTF-8 stdout. It now asserts
  the exact decoded string without printing that scalar. Another attempt
  was invalidated by concurrent changes to captured shared documentation;
  it supplies no behavior result.
- Wide JSON decoding reuses `bytes/unicode.h` at
  `dc01e6cc8c3a9432ac8c7681643b097240e977b7`. Its research record compares
  CPython 3.13.5, simdutf 7.0.0, utf8proc 2.10.0 and existing local C99
  helpers, with licenses and portability decisions. No upstream source was
  imported. Requests 2.32.3 `guess_json_utf` supplies the BOM/null-byte
  selection contract; response state, removal of the BOM and Unicode-failure
  policy remain in this adapter. Wide decoding stays in the bytes core.
- Managed command `cdcd488b6dadf54aea5ba6598daae12cf695` passes **275/275**
  behavior comparisons, zero failing/unresolved, across all six Linux ZX
  frontends and Python native. The report is
  `/tmp/ziran-requests275-wide.json`. The 33 added cases cover eight UTF-16/32
  byte-order/BOM combinations with valid astral text and malformed JSON,
  UTF-8 BOM input, and 16 encoding-detection samples including short and
  ambiguous input. All 118 inventory names remain exercised; the denominator
  is unchanged. This does not establish complete response text codecs,
  character-set inference, JSON keyword hooks or nonfinite values.
  Capture time: `2026-12-16T16:01:47.438Z`, SDK base
  `8d2b20d1688bfd73ec58d6930280b4e7c6fc940e`; frozen imports:
  `405c30c337ad4fb3e762aae8b99301fa9e77ddc9b03b9b41c5eea2d78cd76234`.
- The extended `json_errors.py` compares 29 observations with pinned CPython,
  Linux ZX and Chromium's portable JavaScript runtime using one image.
  Managed command `88a4abe9febc4c89ff4b5a162ad7bc844aaf` passes, image SHA-256
  `eaf64224e56d704c20a761aa58c194933e40cb2a90f7383a334d3cab757df456`.
  This includes saved JSON methods for UTF-16LE/UTF-32BE/UTF-8 BOM input
  and original error positions in malformed wide JSON. The preceding command
  `78db5e5fe1007cbc5d608e348ed0b31df3e0` exited at disk admission before launch;
  it supplies no behavior evidence. No disk threshold was changed.

- Baseline command: `npm run coverage:requests -- --output /tmp/ziran-requests-baseline.json`.
  120/121 cases passed, one failed, zero unresolved; all 118 names exercised.
  Six frontends ran on the Linux ZX interpreter and Python also ran as a native
  executable. The failed comparison was Lua `Response.content` indexing: expected
  112, observed null. This run did not execute a browser or Android target.
- `cc -std=c99 -Wall -Wextra -Werror -fsanitize=address,undefined
  tests/coverage/requests/multipart.c -o /tmp/ziran-requests-work/multipart`, then
  `python3 tests/coverage/requests/multipart.py /tmp/ziran-requests-work/multipart`:
  172 bytes exactly match pinned urllib3, including binary content, UTF-8 filename,
  custom part header and escaped field name. This is a primitive comparison,
  separate from public compatibility totals.
- The runtime bug was an accessor dispatch branch taking precedence over numeric
  sequence dispatch. A fresh managed `make -s -j1 build/ziran-run build/ziran-compile`
  and `tests/zxv/numeric-views.lua` verify byte indexing, mutation, slices and bounds
  through the independent `struct.pack` consumer. The later 219-case Requests
  measurement below also verifies the original case.
- The same freshly compiled ZX01 Lua byte-view image passes in headless Chromium
  using the production C/Wasm provider. A generic JavaScript Runtime harness
  initially failed because it omitted this provider; no runtime patch was needed.
- `tests/coverage/requests/exceptions.py` passes pinned CPython and native ZX:
  secondary bases, class identity, tuple args, `isinstance`, raised `Timeout`,
  preparation errors caught as `ValueError`, and `HTTPError` caught through
  `RequestException`. The Python owner also verified its portable runner.
- `tests/coverage/requests/portable.py` produces the same 14 observations on
  pinned CPython, native ZX and Chromium for multipart preparation, URL userinfo,
  session header removal, empty-data JSON, binary response content, live text
  encoding, shared codec policies and live redirect/status properties.
- All 12 generated examples for Requests and codecs pass: Python, TypeScript,
  JavaScript, Lua, C99 and Java. Generated binding checks for Requests, bytes and
  Python codecs pass. These examples establish their listed calls only.
- The expanded 213-case measurement at `2026-12-16T13:38:11.995Z`, saved in
  `/tmp/ziran-requests-expanded.json`, exposed both implementation defects and
  errors in newly added probes. Python ZX and native each matched 209/213;
  TypeScript and JavaScript each matched 212/213. C99 and Java could not compile
  the new text probe's unsupported helper, and Lua stopped on exported function
  metadata indexing. The aggregate was therefore 0 passed, 213 failing, zero
  unresolved; all 118 inventory names remained exercised. These results are
  retained even though fixes are now in progress.
- Follow-up fixes cover the `data={"unused": None}` preparation branch, the
  text probe's UTF-16 comparisons and Lua constructor field access. Managed
  `tests/zxv/run.sh` passes an independent Python exception consumer plus byte,
  codec, Unicode and metatable checks. This runtime fix is committed as
  `38a5617f1`; the later full Requests remeasurement verifies the affected cases.
- Managed HTTP C99 syntax checks pass with the checkout's `tools/native-env`
  dependency paths. Android Java compilation against `android-37/android.jar`
  passes with a deprecation note. Neither establishes Android device behavior.
- Full 219-case measurement at `2026-12-16T14:49:53.102Z`:
  `CC=clang-19 MAKEFLAGS=-j1 npm run coverage:requests -- --output /tmp/ziran-requests219-final.json`,
  managed command `3672522ae3b93a6fa6dd3252a5dc8882aa15`, passes 219/219 cases,
  zero failing and unresolved. All 118 inventory names remain exercised and
  zero are untested. All six frontends ran on Linux ZX, with Python also on
  Linux native. Frozen import digest:
  `186ebe528a6fd8187c952a5331a482e6f9c200e2ea5bb5404ee3e4905e32e014`.
  The preceding 219-case run passed 214 with five failures; corrected Lua null
  overlay inputs and the explicit generic Python JSON function boundary close
  those measured failures. These totals do not establish full conformance.
- Postcommit measurement at `2026-12-16T14:57:14.007Z`, managed command
  `ae1c50f8dc66ab562b2414bdd4cb399728af`, again passes 219/219 cases on
  every required backend, with 118/118 names exercised and zero untested.
  The report is `/tmp/ziran-requests219-committed.json`, captured from SDK base
  `1dd434b4a656b87b9a4bb56c3fba40d1057096ad` with Requests revision
  `eaab49f1ad80d446442694e4a60ad57f7e22fc85`. Frozen import digest:
  `4b7b8a2c3728c028c48b32bcbe4c43fccc502abb787599ca38a351713dac9d59`.
  A fresh staged package build and verification also pass. Local peer/toolchain
  edits remain identified in the capture; package publication was not requested.
  This local result supplies the saved Requests coverage report, not a CI result.
- Real Fetch loopback command `698021df8595081a970dfd8673b52e6fa50a`
  passes on Linux ZX and Chromium interpreted JavaScript, compiled JavaScript
  and C/Wasm, using the same ZX image (SHA-256
  `bab63b2efa6c030146838eef0fdc39ba8955e84afeeb07d8162c67345bfc5821`).
  `tests/coverage/requests/transport.mjs` compares binary POST/GET, Unicode
  response bytes, headers, 404, size/timeout/network errors, cancellation and
  disposal during an actual suspended image call. It records Fetch invocation
  and server request counts to detect replay. This measures the shared HTTP
  primitive, separately from Requests adapter compatibility totals.
  It asserts that compiled functions actually ran and checks the unchanged
  immediate string ABI with a synchronous UTF-16/NUL provider. A production
  CLI web build also succeeds (`858fc5e5b29b0c30c8bed2894df4226e2d8d`).
- Real Requests adapter command `1f971a864b8ca3c1591ea19f77e50b2d9058`
  passes six observations against pinned CPython in Linux ZX and Chromium
  interpreted JavaScript, compiled JavaScript and C/Wasm. All Ziran hosts use
  the same Python image, SHA-256
  `52bd261dfac374648bd3c5b73f3b08fe48b68e71f7d3601d202f65828ed10d9f`.
  `adapter.mjs` and `adapter.py` compare binary POST, live Latin-1/ASCII/UTF-8
  response decoding, nested JSON from direct and saved methods, multipart wire
  bytes (only the randomly chosen boundary is normalized), HTTPError and Timeout
  catches. Fetch and server counts prove one request per runner for each route.
  The harness also verifies retained native error messages in all browser modes.
  Earlier C/Wasm attempts failed before any request because Python initialized
  an unused RegExp eagerly. Generic lazy initialization in SDK `aca16529d`
  closes that startup failure; this does not add portable RegExp support.
  A production CLI web package of the actual Requests image succeeds, and web
  TypeScript checks pass (`14b7649af25006130df52777eb4b3e3ab8a0`). This is
  local evidence, separate from the 219-case inventory result and CI.
- `python-urllib` staged package build, `zxpm verify --staged` and actual peer
  resolution pass with Python `4e97c41054cd1bac60a0ae6c532487d8d32d8455`.
  Module revision `ab67c5bd0dc62fb8bf48aabb9ebf2bbeb23d03a2` and SDK pin
  `531786bf1` are pushed; CI was not checked.

## Open behavior

JSON diagnostics extension research and local measurements:

- Reused the existing BSD-3-Clause portable scanner in `modules/json`, rather
  than adding a parser to Requests. `modules/json/RESEARCH.md` records review
  of local runtime/Python code, pinned Requests 2.32.3 and CPython 3.13.5,
  jsmn (MIT) and yyjson 0.13.0 documentation (MIT). No upstream C code was
  imported. Requests maps neutral grammar codes and UTF-16 offsets into its
  Python messages, codepoint positions and exception hierarchy.
- Shared JSON module `34da83f244e5d2610d32d1d65180846c58d9d682` is pushed,
  CI not checked yet. All four entries pass six-frontend clients (24 cells);
  the staged package rebuilt from committed module sources verifies. The
  capture records dirty toolchain sources, and no package was published.
- Managed `031cfb257c69a79f3154dba16ff5e1f7936b` compares
  `json_errors.py`'s 23 malformed response documents and two explicit exception
  constructors with pinned CPython, on Linux ZX and the same image in Chromium
  interpreted JavaScript. They match messages, documents, codepoint positions,
  line/column, formatted exception arguments and base types, including astral
  characters, multiline input, a literal NUL, BOM, incomplete numbers and
  trailing commas. This supplements the retained 219-case baseline; the new
  full seven-backend run is pending. It does not establish all decoder options.
- Managed `2f0c5484b5448ea3af5581855a53766f7fe4` stopped before producing
  a report: the reference driver's serializer emitted a literal NUL in a
  diagnostic document, producing invalid JSON. This was a test-harness error.
  After adding control-character escaping to the Python driver,
  `a890e1e847da52f8cec6f9401a3a4f01fbb1` recorded
  `/tmp/ziran-requests242-controls.json`: 241/242 aggregate, with six execution
  paths passing 242/242 each and Lua passing 241/242. Lua's driver serializer
  has the same literal-NUL bug; the coordinator owns its correction. All
  original 219 cases and the fixed 118-name inventory are retained.
- After the coordinator fixed both serializers in SDK
  `f3bccda67f3a3745d416ed62f359a3166b76cc45`, managed
  `7707a1ddcb52bf324e6e0047e073cae15e2f` passes 242/242 cases on all
  six Linux ZX frontends and Python native. The result at
  `2026-12-16T15:43:56.602Z` is `/tmp/ziran-requests242-final.json`:
  118/118 names exercised, zero untested. Frozen imports SHA-256:
  `a9905425a33c6c3d4325413e2e84b305b99f1297e73c4c098ec1707d1361af54`.
  Capture SHA-256:
  `ff16b19a63834a1f8b0c5acb8273d2b99e91ccb2447626c3d4d74bf4d22b33fc`.
  Module `bbb7cbc3d0c4656f4474d26ef32d7adb5168faba` is pushed; CI was
  not checked. Managed `f3db658b74cef89dca9fe513cb2c5f7b3984` rebuilds
  committed module sources and verifies `/tmp/ziran-requests-bbb7cbc-staged`.
  Dirty toolchain and Python peer sources are recorded; no package is published.

The strict wide-decoder integration is committed in bytes
`dc01e6cc8c3a9432ac8c7681643b097240e977b7` and Requests `7ec7c5b`.
Both are pushed, CI not checked yet. Managed
`c5959705996acfc7d6f8a7f487346f0b5209` rebuilt and verified the committed
Requests package, then passed 19 affected Python imports on all six frontends
(114 cells) and six affected shared SDK entries (36 cells). The coordinated
dependency manifests agree with their staged SDK pins. No package was published.

Aggregate run `af7e1d25cddf9fe1dba31a04c1344725be12` executed all 68 Python
entries but rejected its first cell because the compiler binary changed during
execution. Its other five frontend cells passed. Managed
`50029c07d42fb13b7cbc3a93754e40fcdf92` reran the Python cell against stable
inputs and passed all 68 entries. Report generation then rejected an old NumPy
example hash; the original evidence and failure remain outside Git rather than
being relabeled as a pass.

Managed `a1cee7109eff0ddba800e7d30e3eb504b707` refreshed that NumPy row,
published the hash-checked matrices (225 SDK entries and 68 Python entries,
each on six frontends), passed the core work-budget checks, regenerated the
directory from staged module pins and verified all 19 worked examples.
The link checker found zero broken local links. These are local runs; no CI,
release, deployment or installation result is inferred from them.

The following remain implementation or verification work, not exclusions:

- Extend Requests adapter browser transport comparisons beyond the six observed
  cases above and verify Android device behavior. The browser tests cover one
  Python image; the six-frontend 219-case result covers Linux hosts.
- TLS verification options, client certificates, proxies, environment settings,
  custom HTTP verbs, GET bodies and transport-owned request headers. The shared
  HTTP contract currently has explicit restrictions and size/time limits.
- Cookie domain/path/expiry policy, persistence, response extraction and redirects.
- Streamed response lifetime, lazy content consumption, encoding detection and
  arbitrary codecs; response JSON decoding attributes and error timing.
- JSON errors, decoder-option combinations and malformed-input timing beyond
  the measured cases, arbitrary-precision default integers, complete Python
  object-slot/descriptor semantics, malformed wide response text and the complete
  character-set detection policy. The 307-case extension retains raw-token
  numeric hooks, object/pair hooks, nonfinite numbers, nonstrict controls and
  truncated Unicode escapes as required tested operations rather than exclusions.
  Automatic JSON UTF-16/32/BOM detection now
  passes the 33 added comparisons described above.
  Direct and saved `Response.json()` calls now pass nested dictionary/array,
  reserved-key, scalar and null comparisons through an explicit generic Python
  function marker. Unmarked SDK objects retain their existing semantics.
- HTTP digest/proxy authentication, connection pools/retries and request rewind.
- Complete nested namespaces (`utils`, `cookies`, `auth`, `adapters`, `urllib3`,
  `logging`, `ssl`, `warnings`); a passing namespace probe measures its listed
  operation only.
- The former portable 4–6 positional argument overload conflicted with upstream
  `files`/`data`/`params`. It has been removed, and the existing suite caller now
  uses the upstream ten-argument layout on every frontend. The 219-case run
  verifies the retained prepared-call cases with that layout.
- Additional multiple-base exception paths beyond the measured constructor,
  catch and preparation/HTTP error cases.
- The former `urllib.parse` license metadata gap is closed by the separately
  verified correction above; it adds no behavior or inventory names.

No release, deployment or installation was requested or performed.

## Earlier required shared core gate failure

After the final behavior capture, `01b603934a3e3ee42828122de75f8d7b223c`
runs the unchanged required `npm run check:core` against the refreshed 228-entry
SDK example matrix. It fails existing work/allocation budgets: bytes allocated
objects 5388 to 8355 and accounted bytes 650866 to 935420; statistics objects
6179 to 9860, bytes 817780 to 1143548 and interpreted instructions 796 to 981;
time objects 6117 to 11138 and bytes 774216 to 1218350. No budget or baseline
was changed. Attribution and repair belong to the shared compiler/core owner;
this was an unresolved gate at that checkpoint despite the passing library
observations. Later passes and the current exception-factory gate are recorded
above; this failed receipt remains part of the history.
