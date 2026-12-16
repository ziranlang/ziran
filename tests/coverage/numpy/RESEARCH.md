# NumPy 2.2.4 compatibility: upstream/local C99 research, license and fit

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

Scope: pinned NumPy 2.2.4 compatibility for `modules/numpy`
([ziran/numpy](https://git.waozi.xyz/ziran/numpy)) per
[modules/compatibility.md](../../../modules/compatibility.md) and
[modules/repositories.md](../../../modules/repositories.md). Reference
semantics were observed empirically by running the local CPython NumPy
2.2.4 installation (`/usr/lib/python3/dist-packages/numpy`, package files
matching the sha256 pins recorded in the coverage inventory) together with the
upstream documentation and focused tagged constructor and pocketfft source
reads cited below. No upstream source text was imported for this milestone,
and no clean-room provenance is claimed for pre-existing module code; this
document records observed upstream behavior and this milestone's own edits only.

## Removed ndarray attributes

Pinned NumPy 2.2.4 keeps `ndarray.itemset`, `ndarray.newbyteorder` and
`ndarray.ptp` in its class descriptor table, but reading any of them from an
instance raises `AttributeError` with a removal diagnostic. Reference job
`2c3246fe85d33e03d66148e7b43a7b2f92c7` observes these diagnostics and
separately observes the class descriptors. The tagged upstream
[`getset.c`](https://github.com/numpy/numpy/blob/v2.2.4/numpy/_core/src/multiarray/getset.c)
confirms that behavior. Its BSD-3-Clause C implementation requires
`PyArrayObject` and the Python C API; importing those wrappers adds no portable
primitive. Reuse Ziran's existing property descriptors and exception protocol.
Keep the names and NumPy-specific messages in `py_numpy.h`'s shared array
constructor so arrays returned by both NumPy entries receive the same behavior.
No new core, frontend special case or third-party implementation is added.

Initial new-fixture run `0150a9f84e623f8c49c51ef0f12fccf3e836` stops
before its first behavior observation because its Python operator import lacks
the `op` alias. Corrected fixture plus constructor implementation in
`86ad8641ccc93d9fa4caddc4e1bc55a8e42a` passes **9/9 focused cases
on all seven paths**. It retains every preceding 696 case ID and the fixed
605-name inventory. The fixture reads the properties through the shared
`operator.attrgetter` and `functools.partial` callbacks, catches actual
`AttributeError`, compares exact diagnostics and checks unchanged scalar,
empty-array and matrix contents. Receipt
`/tmp/ziran-ndarray-removals-corrected/focused.json` records capture
`fd83f646daff7d8058afc318752d6309d0ba07a99344c5d4548cb2b02740ec30`
and frozen imports
`eda231f0c8342dbc07c631b3a2fb8576611f0d10c73569ece6c36d45ea3b3aed`;
capture, artifacts and imports are stable. This focused result does not update
the published full-suite score. Class-level descriptor behavior, assignment,
deletion and Python builtin attribute handling require their own checks.

The complete follow-up regression in
`d6e45bb7b1956ea8d6f7db943d1992275950` passes **705/705 on all
seven paths**, with **605 names, 580 exercised and 25 untested**. Report
`/tmp/ziran-numpy705-removals-final.json` records
`2026-12-16T19:00:30.867Z`, SDK base
`e5baa7da39f19636b1dd7dff1d2b6b4f3514ce26`, capture
`d753d713c21202f62acbb5a1036b52a9f0a628ef7e759967d318b030716cb472`
and frozen imports
`56346b0cf77f79b00a8b0bf64d2994a3cf58c07dd72c13ddad06148f456a14fe`.
All three stability flags are true. The same command compares all **67**
`removed_attributes.py` observations exactly on Linux ZX and Chromium, then
stops because a concurrent Python `_sha3` addition changes the representative
example inventory. That later failure does not invalidate the completed frozen
suite or browser comparisons.

Resuming only unfinished checks, `dbef2527780057aded5cdaea260d240ea17a`
builds and verifies both NumPy package entries and checks both C interfaces.
It then stops before any core workload because `_sha3` lacks the new six-cell
example evidence in the core validator. Package, Python peer and toolchain
dirty-state warnings remain explicit. No budget is changed and no gate pass is
inferred from the earlier nine-workload run.

After the import inventory is regenerated by its owner,
`2ae441b31f9cb7bb1203d7ebdc4ea92e9951` passes all **12** NumPy/linalg
frontend example cells and the focused nine-case Python image in Chromium.
The evidence at `/tmp/ziran-numpy-removals-consumers/results.json` is handed
to the new 69-entry Python matrix owner, preserving the original 68-entry
matrix and its history. This command then exposes a separate generic Python
builtin gap: `hasattr(array, name)` and `getattr(array, name, default)` propagate
the descriptors' `AttributeError` instead of returning false/default. Repro
`/tmp/ziran-ndarray-removal-builtins.py` and its `-reference.txt`/`-zx.txt`
outputs preserve all six mismatches. The shared compiler owner takes
`src/compiler/python/compat.h`; no NumPy-specific compiler case is introduced.
The compiler owner fixes the shared lookup in SDK
`8f71bde659680a65ff8e331f49ee91773527b6c4`, reading successful descriptors
once and preserving exceptions outside the `AttributeError` family. Its
extended existing Python attribute fixture matches CPython on ZX, native and
Chromium in `3e22df30246b0a092a69ef35289f720faf18`. The earlier parent
attempt `dc11b9cedf462267ce8242f7a157e5587239` stops at construction of a
user-defined exception subclass, before descriptor observations; that separate
shared Python gap is assigned to the Python module owner.

The actual NumPy consumer recheck
`a3071bd1aad89146dba0092aaf8e45c8d047` passes all **36 observations**
in `removed_attribute_builtins.py` against NumPy 2.2.4 on Linux ZX, a native
executable and the same portable image in Chromium. It checks false/string/None
defaults for all three removed attributes on scalar, empty, matrix and
linalg-produced arrays. This closes the observed builtin lookup mismatch;
it does not establish class-level descriptors, assignment or deletion.

After the separate `_sha3` owner commits the 69-entry Python inventory and
414-cell report, fresh core check
`efebe3bf27b590fd07d4ea336b780365ed02` passes all **nine** existing
output, work and matched-CPU timing budgets. No budget or baseline changes.

The subsequent shared exception-subclass revision is Python
`e600ed3d21dcaa1865b2ecfe1bac7dab22c0b80d`. Its owner verifies six
fixtures against CPython on ZX, portable JavaScript and native execution plus
12 frontend cells in `5ca75c893a97c862f182a8a577e540fb6766`. The
first temporary harness attempt overwrote its image with stdout and stops
before the portable comparison; the corrected run rebuilds the image.
Forward dependency manifests are checked from the leaves outward:
`a7ad971e1364c21fbf0426bf2889eecd5580` builds/verifies compression,
regex and urllib; `39f3f0fc5b7f47b864b18f25579a7f0bac53` builds/verifies
NumPy and Requests. Dirty toolchain, package and peer warnings remain explicit.

That latter command also passes **705/705 on all seven paths**, with exactly
the same case IDs and fixed inventory, after the shared factory change.
`/tmp/ziran-numpy705-factory-final.json` records
`2026-12-16T19:25:14.555Z`, SDK base
`abd74e54fc0907f1656cce12370a36eef8c990e8`, capture
`235edfa2f45e4a3b6ce69a90fdab0f11be3c0d51437ceb02e65008e5f7faed44`
and frozen imports
`3c041e6e8f645109e6523c9198108079e20dfcf0a99d579daf6f0a12a72657ff`.
All three stability flags are true. It also passes all 307 Requests cases,
then stops at representative example inventory drift from the next `_blake2`
draft. No consumer or core tail pass is inferred. The new factory's eager
setup bindings also have a separately reported statistics work-budget
regression; its owner is reducing that cost without relaxing the budget.
The earlier nine-workload pass above does not validate this later source.

The targeted repair in Python
`bae6442f5e3ae26fbbf2efd536fd6b15148f782d` shares the setup callback.
Managed `2a8ea18086e1aaa9192e78219a639b774bff` passes the original
statistics work and timing gate at **944 interpreted calls**, below its
unchanged 955-call limit, and matches all six exception/class fixtures with
CPython 3.13.5 on ZX, portable JavaScript and native execution (**18** host
comparisons). This closes that measured regression. It does not replace the
pending complete nine-workload core check or imply a full library recapture
against the repaired source. The forward caller pins select this revision;
newer math/text peers require separately coordinated manifest verification.

Resuming only the interrupted example tail,
`8847000bb342876bd62930c0794a2d41eba8` passes all **48 affected
frontend cells** with the repaired Python source: `_json`, Requests,
`urllib.parse`, regex, zlib, gzip, NumPy and linalg on each of six frontends.
The receipt at `/tmp/ziran-removals-factory-consumers/results.json` is handed
to the 70-entry matrix owner without editing its aggregate results. Compiler
SHA-256 is `c26c9ce45cb65961dd12af52356aac7f26bd8072de4ff49b279e51745499aea2`;
runner SHA-256 is
`3d69ad2657b502955f7b6496c21f39c3843b5ac1a16bbf53b592d45102b35f64`.

The dependency-only follow-up selects Python `bae6442`, verified Math
`6f61ff1`, Text `a1cb6e0` through regex, and the coordinated Text/Files/Zip
peer revisions. Leaf command `15afd6a2a643e8845cb1e960684407496fe5`
builds and verifies compression, regex and urllib. After Zip advances,
`0b9e3bfb11751b8eb136e2386684ac98a152` separately verifies the changed
compression manifest. Final NumPy package command
`43457bd16cbaa647d6086348616a1fc3c669` builds and verifies both entries.
NumPy manifest commit `297d720bf48b5d7fd08be22b1fcbcf91247771c2`
pins compression `1ebb7c477add1f058a16bcfc0ba25db1970fcb94` and regex
`1371e14a1aebafafa62fdebf35933e054d390537`; all are pushed, CI not
checked yet. Explicit dirty toolchain/Python warnings remain in the receipts.
These are staged package checks, not registry publication or a new full-suite
capture. The historical 705/307 captures above retain their original source
hashes and times. The complete nine-workload core gate is still pending the
joint coordinator; no earlier pass is substituted. Python's bounded `bae6442`
manifest still has its earlier Math pin; that transitive metadata edge is
assigned to the Python owner's following verified cohort. No complete graph
closure, release, deployment or installation is claimed.

The next exploratory mutation check,
`c8b68e6782ab7503bad18a73fdf0674c2294`, stops on the first `setattr`:
ZX reports an uncaught runtime `TypeError: cannot assign property`, while the
reference reports `AttributeError` with a read-only attribute diagnostic.
The reference has nine observations, but no ZX pass is credited and later
deletion/read observations are not reached. The repro and outputs remain at
`/tmp/ziran-numpy-removal-mutations.py` and its `-reference.txt`/`-zx.txt`
siblings. Mutation and class descriptor compatibility remain open.

The shared compiler owner verifies generic Python property mutation behavior
in `f0ed6dd988f68221f707f7a67a8bee425ba4` and commits SDK
`e0bd27d26a51323d340be8cc55c6aacc15112f9d`. The neutral C99
delete-property probe matches ECMAScript on ZX, portable JavaScript and native
execution in `98d362da91eb6fdada5d924ee804efbf88a4`, whose browser tail
then fails because this task's browser harness inserts extra newlines between
C99 output fragments. The corrected harness in SDK
`8a12da60d6e223b22a34ef37c5f5f31b958e5c61` honors output kind. Managed
`a1116bea1a5bb08dd3891a6eba7f8c6eef1e` then matches all ten primitive
observations and the 36 saved NumPy builtin observations exactly in Chromium.
The primitive owner commits and pushes SDK
`74350fe325ebce189554896bff21837bc347f4cd` after reviewing those
receipts. This supplies the missing primitive check, not a NumPy mutation pass;
NumPy-specific hooks and the expanded mutation fixture remain future work.

## Mutation implementation and focused seven-path verification

The common array constructor now adds setters for the three removed names,
raising the pinned read-only `AttributeError` without first reading the
throwing getter. A bound deletion hook keeps the same diagnostics and uses
the neutral `zxv_delete_property` for other properties, inspecting keys
without invoking getters. No upstream code or frontend special case is added.
The original tagged NumPy BSD-3-Clause descriptor research above remains the
source for the adapter policy; the generic shared primitive is already
verified independently.

Managed `812c1f98ae95654ed573b7a7eb8eaa2dec2f` reaches all **144**
observations. The exact output comparison fails only for the known linalg
numeric representation difference (`0.0` versus `0`), before native/browser
checks. Its output is preserved. The fixture now checks each post-attempt
`tolist()` value against its pre-mutation copy, while retaining all repeated
builtin/direct setters/deleters and exact exception messages. Corrected
managed `c4a93c04de4732efa9e7a0adbb120161408b` was waiting without a
child process. After the main coordinator allowed bounded CPython/ZX checks
outside the heavy-test lock, exact cancellation
`5c503ca70672c24b659d8631511e638811c7` stopped that waiter and the original
Requests waiter. Both original IDs were read at terminal 143 before replacement.
First light command `6522cc8581619fb194c06b34e4532326d529` failed before
compilation because `/usr/bin/time` is unavailable. Corrected
`b3d1f8a3cd4aa389b690280097ce7f09ad30` uses Python resource accounting
and passes all **144 exact CPython/Linux ZX observations**, with all **36**
recorded inputs unchanged. It takes 0.902 seconds with maximum child RSS
68,572 KiB. Evidence is `/tmp/ziran-numpy-mutation-light.EtowZx19`.
The untouched native/Chromium tail
`26d5b364ce6fd838cfb4959f427cc1b69e4e` is read at terminal zero:
both targets match the same 144 reference observations and saved image.

Eighteen additional seven-path cases cover setters and deletion for scalar,
empty and matrix arrays, reusing the existing generic `Values.set` callback
from `pylibs/java_values.c` and bound `__delattr__` via `functools.partial`.
No code is added to that binding. The 705 existing IDs and fixed 605-name
inventory remain. The focused measurement below passes these new cases;
class-level descriptors and complete
array attribute policies remain open.

## Index expressions: shared implementation and focused Linux ZX check

The pinned BSD-3-Clause
[`_index_tricks_impl.py`](https://github.com/numpy/numpy/blob/v2.2.4/numpy/lib/_index_tricks_impl.py)
and [`s_` documentation](https://numpy.org/doc/2.2/reference/generated/numpy.s_.html)
define `s_` as preserving its input key and `index_exp` as wrapping non-tuples.
Both preserve existing tuples and expose mutable `maketuple` state. Reuse
`python/py_values.h`'s tuple representation and `py_common.h`'s truth protocol;
these API choices need no new numerical primitive. No upstream source is
imported. Existing `numpy_index.h` grid helpers, `numpy_shape.h` broadcasting
and `math/range.h` range planning are the owners for later grid operations.

The shared slice work is coordinated with the Python and compiler owners
before edits. `python/py_slice.h` now supplies `py_slice_new`, retaining raw
bound identity and readonly fields, with `indices` using the existing
`math/range.h` plan. The new `python/slices.c` entry exposes that constructor
to every frontend. The compiler owner routes generic slice syntax through it;
NumPy owns only key identity and tuple wrapping in `numpy_index.h`.
CPython 3.13.5's PSF-licensed
[`sliceobject.c`](https://github.com/python/cpython/blob/v3.13.5/Objects/sliceobject.c)
is a semantic reference: its wrappers require Python's C API and are not
copied or linked. The existing BSD-3-Clause range implementation remains the
portable numerical primitive. No NumPy-specific compiler path is added.

Format/binding command `3a6d95d3b8df10acf9c98b2d54b81bc7cca1` passes.
Package command `0b9cf680946241460f2399bf4b1ffc5be101` builds and verifies
both NumPy entries at `/tmp/ziran-numpy-index-package.eFTYyQDh`; dirty package,
Python peer and toolchain warnings are explicit. This is an artifact check.
Managed `c1bbdf828c41012fddef51b9e3b4874337a8` then passes **50 exact
CPython/Linux ZX observations**, including key/tuple identity, mutable
`maketuple` truth, mixed multidimensional slice syntax and deferred bound
conversion. All 36 recorded inputs are unchanged; elapsed time is 0.600
seconds and maximum child RSS is 66,572 KiB. Evidence is
`/tmp/ziran-numpy-index-light.irlrlvng`.

Twenty additional comparison cases retain the preceding 705 and the 18
new mutation IDs, for an intended **743-case** regression. Their full
seven-path measurement remains pending. The fixed inventory is still 605
names; no aggregate or site score is refreshed from these focused checks.
Both names remain untested in the last complete seven-path report.
Full array indexing/view semantics, IndexExpression slot/deletion behavior,
slice type/repr/equality/hash and arbitrary-precision indices remain open.
Integral floating values still lose type provenance at the shared boundary.

The new slice example initially adds ten operations and eight value assertions; pinned
CPython command `9a35524e8d8036a25140136de2502b36a07f` passes them.
Only the coordinated CASES entry and additive `builtins.slices` generator row
are owned here. The Python owner handles complete regeneration and matrix
verification, preserving all previous 70 entries and recording new entries
explicitly. Initial shared-entry command `54f6b304ade41b13b046aa1bdf044bdbc069`
passes five frontends, but Lua rejects the example's bare property-read
statement. The example now explicitly asserts the same missing start value is
`None`, retaining ten operations and strengthening it to nine assertions.
The owner adds generic `is None` rendering. Command
`ac88fff95b1304219e854f1c9d7e2c31b6b6` passes Python, TypeScript,
JavaScript, Lua and Java; C99 exposes a missing boolean box in that new generic
comparison rendering. After the owner corrects the renderer and regenerates,
`3847e53c3b55472ab0bece5128ef751a61eb` passes the remaining C99 cell.
Both runs keep recorded inputs unchanged. Evidence remains at
`/var/tmp/harmony/ziran-slice-entry-six-light.f5a22ea7` and
`/var/tmp/harmony/ziran-slice-entry-six-light.sowjzu2u`. The slice module now
declares read-only bounds, typed tuple indices and one/two/three-argument
constructor overloads; `modules/python/SLICES.md` documents behavior and limits.
Directly read `3191c4fcfb05287f128deb25ffc62dd3fe7d` passes the complete
72-entry matrix (432 cells) and six 72-entry aggregate programs. Directly read
`88ddb8dfb6aafbf2a9ff028b2fe92af900dc` passes 65 slice, two assignment,
27 attribute and 20 C99 formatter observations on native Linux and Chromium;
all eight saved image/reference hashes remain unchanged. The separate shared
compiler integration is pushed as `b923e85ec`, CI not checked yet.
Shared Python slice module
`5dac21aecc4110d322701045984299d716211f2d` is pushed, CI not checked yet.
Its six owned paths include only slice source/declarations/docs and the slice
manifest entry/document asset; unrelated Python work is preserved. The first
portable package attempt `7d017dfd10354f601ed756f2c247dc354db6` stops
before building because the concurrent MIME dependency still pins the prior
HTTP revision. After its owner aligns that edge, directly read receipt
`1f7d99f45edd54ad25dc39cfb4f909c777b2` passes all ten Python entries
and verifies 22 staged files, including slices, at
`/tmp/python-mime-final-package`. That artifact records the precommit dirty
package and toolchain, so it is not a clean publication build. No package
publication, release, deployment or installation occurs.

## Focused portable regression follow-up

Command `586024f5f49e2905a091511f5cadb9bb47d1` preserves a failed first
38-case check: nine new deletion probes call an unavailable
`operator.methodcaller`, and new C99 key locals omit value boxing. The probes
now bind the array's actual `__delattr__` through existing `functools.partial`
and box the C99 key. Python uses builtin `delattr` for the reference call.
All 18 mutation IDs, 20 index-expression IDs, inputs and observations remain.

Corrected command `0ec52da9fe234d7403e9bd0401de6a6da573` passes
**38/38** on Python, TypeScript, JavaScript and Lua ZX. C99 and Java stop
because the new test recipe reads a tuple marker from a null result. Adding
the same null guard already present in the other recipes and rerunning only
these two remaining frontends in
`4c2408fff76a1ddec6320dd79f40159aaaff` passes **38/38** on each.
Both runs retain every recorded input unchanged. The first uses 6.202 seconds
and maximum child RSS 177,400 KiB; the two-frontend continuation uses 2.412
seconds and 179,888 KiB. Receipts are
`/tmp/ziran-compat-six-zx-light.nKDSbq` and
`/tmp/ziran-compat-six-zx-light.KdEaPO`.

These initial portable observations do not form a 743-case aggregate. The
fixed 605-name inventory and last full 705-case capture remain unchanged.

The queued seven-path command `72190f87b2b44e7458c6d3125a9693db7a2e`
terminates before observations because `src/compiler/java/parser.c` changes
while freezing compiler inputs. Its Requests tail is not run. After the Java,
Python and shared runtime owners report stable sources, replacement
`179cd1c442d4322525a6df54f4235f4e21dc` now finishes at terminal zero:
**38/38 NumPy cases pass all seven paths**, alongside 15 Requests cases.
`/tmp/ziran-numpy-mutation-focused.jpMVI8/focused.json` records capture
`f479d394d39ef7414a4175468c94f000a52cc6d251f81685cf56765de34f8ac4`
and frozen imports
`edb11d4558504b5280a3a8c6598841b5af8edad5acc75ac21806e447643a9b1b`.
All three source/artifact/import stability flags are true. This establishes
the 18 mutation and 20 helper probes on six ZX frontends and Python native,
not the complete 743-case regression or full ndarray indexing semantics.

## Linked nested iterator milestone

Research for `nested_iters` checked the existing C99 cursor in
`numpy_callable.h`, shared Python iterator/value protocols, NumPy coordinate,
stride and broadcast helpers, and the pinned upstream
[C wrapper](https://github.com/numpy/numpy/blob/v2.2.4/numpy/_core/src/multiarray/nditer_pywrap.c)
and [API documentation](https://numpy.org/doc/2.2/reference/generated/numpy.nested_iters.html).
The upstream wrapper requires `PyArrayObject`, Python's C API and NumPy's
`NpyIter_AdvancedNew`; it is not an independently portable C99 primitive.
Its BSD-3-Clause license permits reuse with notices, but importing it would
also require the unported array/iterator runtime. No upstream source text is
copied here. Reuse the existing Ziran C99 cursors, dtype/storage views and
coordinate helpers, with axis groups, option defaults and linked state in
the NumPy adapter. No neutral algorithm is duplicated into a frontend.

Pinned reference jobs `551813619493226da828084875a187ba9c54`,
`356b52d9c2c4064f6178c5c869d99c205dc4` and
`d8d7cedb19022d3ab4090ceb85c9c1a0a0e2` establish absolute operand-axis
mapping, empty groups, selected errors, contiguous traversal and state timing.
The first parent `next()` preserves an already-started child; successful
subsequent advances reset descendants. Exhausting a parent preserves its
child's position. Parent close leaves children usable. Reference query
`58b84968d598d0aa197150c674ccbbdd29d4` exited 139 while exploring a closed
child; this supplies no passing observation and crash compatibility is not
claimed.

Initial implementation run `35ae14d736e50c0a885f919675a6a44a8627`
matched 89 observations before an erroneous property access on a null axis.
After fixing that boundary and the remapped-shape diagnostic, managed
`b3fe9c66078699c326aee2d8160fc7a70a7b` matches all **99 observations** in
`nested_iters.py` against NumPy 2.2.4 on Linux ZX and Chromium using the same
image. This is separate from the frozen frontend comparison.

The first focused seven-path run,
`9212493cf5c60c23357ee5965faa0b2ab3ac`, records **34/35 all-path passes**,
with stable capture/artifacts/imports. Only the explicit null-axes case fails
on Lua: generic `functools.partial` trims a trailing nil before calling NumPy.
The fixture now supplies an explicit empty flags list so that the axis slot
reaches the adapter, and the adapter preserves a directly supplied nil slot
before shared optional-argument parsing trims it. The partial helper's
trailing-nil behavior remains a separate shared-library gap; this milestone
does not claim it fixed. The failed receipt remains at
`/tmp/ziran-nested-focused-v1/focused.json`.

Corrected focused run `a8799d9925757ab95a57862fef1650aefee0` passes
**35/35 on all seven paths**. Receipt
`/tmp/ziran-nested-focused-v2/focused.json` records capture
`1b78118d4be40ae672ac3075c54fe1d30f8284a0171a687e6c0453f975c2fe53`
and frozen imports
`1f4a250715adb2788b8abb9d7977a2fc43869736942dabb7d8b13becfde47053`,
with stable capture/artifacts/imports. Managed
`8203a6368e389af69c08b645bd21366b53b8` also passes a direct Lua nil-axes
call and the new focused Python image in Chromium. The initial standalone Lua
command `a4f2e7c5c3b860f163e0c39eca3da03aaf58` used an unsupported absolute
Lua require path and never reached NumPy; the corrected command uses the
supported relative import. No replacement runtime is involved.

Full regression `701554aabe9cd6b14f56072e0064d56d2307` passes
**696/696 on every required path**, including all 661 preceding cases:
Python ZX/native, TypeScript, JavaScript, Java, Lua and C99. The fixed inventory
is now **605 names, 577 exercised and 28 untested**. Raw report
`/tmp/ziran-numpy696-nested-final.json` records
`2026-12-16T18:40:26.980Z`, SDK base
`73770b43d1a84ed3ba2ef9a94a83a9a7b58f5c9a`, capture
`a0311cbd7180d76a2cb798531e1e055a49a8ef22608a2aea0ad84411613dafd4`
and frozen imports
`efc126c548396d872c057a64e50cef14e1cf843b5e8b03a906fee17f623f44c6`.
All three stability flags are true; dirty-source provenance is retained.
This verifies shared cursor regressions as well as the newly exercised member.

Affected examples `_json`, Requests, urllib.parse, re, zlib, gzip, NumPy and
NumPy.linalg pass all **48 frontend cells** in
`31f4eb1f9a52844549cd562a5280f5fe5532`. These representative examples are
separate from the upstream behavior comparison. The parent-owned core repair
also passes the unchanged nine-workload `check:core` gate in saved job
`8085dd880a8fd51a9a088089c73d6619a45a`; its actual terminal result was read.
No budget or baseline was relaxed. This does not erase the earlier failed
core gate recorded in the Requests research.

Final dependency manifests select Python `3e8149422b0b`, regex
`7522b15ebc5e` and compression `65f223f618ce`. Managed package build
`afa92090ba5632ed02a0536b3ad7736633d8` builds both entries, then stops
because staged verification needs an explicit launcher path. Corrected
verification `506e9472399ef9c6d7b23f3e41bffa10d303` verifies those same
artifacts with `--ziran ./ziran`; no build was substituted. Package and
toolchain dirty-state warnings remain recorded. The same corrected command
accepts the complete Python example report: 408 unique frontend cells and
six aggregate entry points, merging the 48 affected cells above and the
12 CSV cells from `315eb7a92c8cfa8f7f645d27a0e2f9f5269c` without
changing other measured results. No package or site was published.

All 661 previous case IDs and the independent **605-name denominator** are
retained; the new cases attach to the existing `nested_iters` member. A focused
receipt does not replace a full-suite measurement or update the published
coverage counts. Remaining nested/nditer gaps include complete flags,
buffering, requested dtypes, casting, allocation operands, general strided
layouts, shape introspection/coalescing, all lifecycle methods and exact
argument conversion/error timing. In particular the runtime's integer versus
integral-float distinction is still incomplete. No eager coordinate/value
materialization substitutes for the linked iterator implementation.

## Verified dependency closure recheck

Managed `7353895339d9dc0d44afd5d1d54104878919` rechecks the unchanged
**661-case** behavior inventory after aligning Python and its compression and
regex dependency paths. All seven required Linux backends pass 661/661:
Python ZX/native, TypeScript, JavaScript, Java, Lua and C99. The fixed public
inventory remains **605 names, 576 exercised and 29 untested**.
`/tmp/ziran-numpy661-final-cohort.json` records validated capture, stable
artifacts and stable imports at `2026-12-16T18:12:50.565Z`, SDK base
`0a44ab20e052e5dfeed7efa5ac061cbd870e9309`. Capture SHA-256:
`bfffbb12de9ba86b8b60851b1037cfa94b251c5814be121e201a5ff8e2822a78`;
frozen imports:
`d19625ff96aaffd49b2460b02ee4bbe8f763367bde4fd26f95620484a732b82a`.
No NumPy algorithm or public inventory changed in this metadata-only closure.

Local staged package checks `4bc62f95137926be300e1b2f07ec351cc19c`
verify both NumPy entries with the coherent final text/JSON/Python package
chain. Toolchain, package and Python peer dirty warnings remain explicit;
these receipts do not establish publishable clean-package provenance.
The 48 affected consumer cells in managed
`9666b1c6f390e24d6a0b6872bd704cbf304c` include `numpy` and `numpy.linalg`
on all six frontends. These are representative examples, separate from the
661-case upstream comparison. All known semantic and namespace gaps below
remain open.

## Baseline and inventory

Measured quiet-window baseline before this milestone (all backends agree):

- `numpy: 564/564 behavior cases pass; 0 fail; 564/605 features exercised
  (93.22%); 41 untested.`
- The 605-entry inventory denominator in
  [inventory.json](./inventory.json) is unchanged by this work; probes only
  attach observations to existing features.
- The 41 unprobed features at baseline: apply_along_axis, apply_over_axes,
  c_, char, core, ctypeslib, dtypes, emath, exceptions, f2py, flatiter,
  fromfunction, frompyfunc, get_include, index_exp, info, lib, ma, mgrid,
  ndenumerate, ndindex, nditer, nested_iters, ogrid, random, r_, rec,
  recarray, record, s_, show_config, show_runtime, strings, test, testing,
  typing, ufunc, vectorize, ndarray.itemset, ndarray.newbyteorder,
  ndarray.ptp.

## Upstream code assessment (license, portability, fit)

### NumPy 2.2.4 C internals

- License: BSD-3-Clause. License-compatible with this module's BSD-3-Clause
  file, but importing source would require retaining upstream notices and
  tracking upstream churn. LICENSE.txt was read at the v2.2.4 tag (NumPy
  Developers copyright header plus the three redistribution clauses); no
  upstream source text was imported into the module, and the provenance of
  pre-existing module code is not re-asserted here. Upstream
  project: https://github.com/numpy/numpy (BSD-3-Clause,
  https://github.com/numpy/numpy/blob/v2.2.4/LICENSE.txt), release
  https://github.com/numpy/numpy/releases/tag/v2.2.4, docs
  https://numpy.org/doc/2.2/.
- Portability: the upstream C tree is not plain portable C99. The published
  tree layout for the v2.2.4 tag
  (https://github.com/numpy/numpy/tree/v2.2.4/numpy/_core/src) mixes
  hand-written C with SIMD-intrinsic, generated-dispatch and vendored-C++
  areas (pocketfft). Direct read for this assessment:
  https://github.com/numpy/numpy/blob/v2.2.4/numpy/_core/src/multiarray/ctors.c
  — `_arange_safe_ceil_to_intp` (~line 3103) raises `ValueError: arange:`
  `cannot compute length` for NaN and `OverflowError: arange: overflow while
  computing length` outside `npy_intp`; `PyArray_Arange` (~3128) casts `start`
  and `start + step` through the target dtype's setitem before the typed inner
  loop; `_calc_length` (~3215) reuses the same safe-ceil guard. The rest of
  the tree stays structural: v2.2.4 `.gitmodules` additionally vendors
  `svml`, `x86-simd-sort`, `highway`, `pythoncapi-compat` and `vendored-meson`
  submodules. Every upstream layer is
  also coupled to NumPy's own object model (`PyArrayObject`, `npy_intp` dtype
  machinery, Python C-API refcounting, `import_array`). The Ziran adapter stores flat
  row-major leaves in the `zx_value` runtime with shape/dtype metadata as
  plain values, so upstream array cores cannot be linked without a shim
  emulating most of NumPy itself. Fit: poor; semantics-only reuse.
- Random: `numpy/random` is a separate C extension (MT19937 + Generator
  architecture). Reproducing NumPy-exact streams requires the MT19937 core
  plus NumPy's SeedSequence; this is a known open gap, not a fallback —
  `random` stays listed as unprobed until implemented for real.

### Netlib LAPACK / BLAS

- License: BSD-3-Clause (compatible; https://www.netlib.org/lapack/ and
  https://www.netlib.org/blas/), but the reference implementation is Fortran
  with f2c/LAPACKE C wrappers, column-major layouts and its own memory/ABI
  conventions (LAPACK_WORK_MEMORY, workspace queries).
- Fit: embedding Netlib sources would vendor a large Fortran tree next to
  maintainable portable kernels and fight the adapter's row-major `zx_value`
  tensors. Rejected in favor of the owner's `math/ziran_linalg.h` dense core
  (complex SVD,
  symmetric/Hermitian eigendecomposition, triangular solves), which
  `numpy_linalg_dense.h`, `numpy_linalg_svd.h` and `numpy_linalg_eigen.h`
  already bind. Dense kernels stay upstream of NumPy in `ziran/math`; NumPy
  owns only array shapes and dtype rules per compatibility.md.

### FFTPACK / pocketfft

- Upstream NumPy 2.2.4 uses pocketfft_hdronly.h, the C++11 header-only
  pocketfft implementation (BSD-3-Clause,
  https://github.com/mreineck/pocketfft), read at the pinned v2.2.4
  submodule commit 33ae5dc94c9cdc7f1c78346504a85de87cadaa12 (`.gitmodules`
  records `numpy/fft/pocketfft` as a submodule): `pocketfft_hdronly.h` there
  is 3635 lines and requires C++11, and the pinned LICENSE.md carries the
  Max-Planck-Society three-clause BSD license. Vendoring would import a
  notice-bearing C++ tree for results the coverage
  suite checks at tolerance. `numpy_signal.h` implements the
  NumPy-observable fft/ifft/rfft/fftfreq/rfftfreq contracts directly in C99
  (`double complex` DFT). Small-N exactness is verified against the reference
  interpreter. Open gaps: large-N performance and worst-case accuracy relative
  to pocketfft remain unmeasured; adopting upstream pocketfft stays an option
  only if those become requirements.

### Reuse choices actually made

| Capability | Reuse | Where |
| --- | --- | --- |
| Dense linalg (svd/eig/solve/tensors) | `ziran/math` `ziran_linalg.h` | `numpy_linalg_dense.h`, `numpy_linalg_svd.h`, `numpy_linalg_eigen.h` |
| Calendar math for datetime64/busday | `ziran/time` `gregorian.h` | `numpy_dates.h` |
| IEEE-754 bit patterns for npy/npz/half | `ziran/bytes` `ieee754.h` | `numpy_io.h`, `numpy_methods.h` |
| Python value protocol (args, tuples, exceptions) | `ziran/python` | `py_numpy.h` via `py_common.h` |
| Everything else (ufuncs, indexing, dtype rules, fft, io) | local C99 | `modules/numpy` headers |

Shared module paths are owned by their own packages (`modules/math`,
`modules/bytes`, `modules/time`); this milestone changes nothing in them, per
coordination with the owners.

## Observed upstream semantics (pinned NumPy 2.2.4, empirical)

Upstream values below were confirmed by running the pinned interpreter.
The initial 580-case run had frontend compilation failures; the subsequent
581-case run and the latest 624-case run below compare every required path.

- `np.arange`: int inputs with no float dtype produce `int64` with exact
  integral counts (`arange(5,1,-2)` → `[5,3,1]`); float inputs produce
  `float64` computed as `start + i*step`; explicit dtype casts every element
  (including integer wraparound such as `uint8`:
  `arange(254,260,dtype=uint8)` → `[254,255,0,1,2,3]`). With an integer
  dtype the start scalar is cast strictly and the step weakly on the first
  in-loop addition, so `arange(-1,3,dtype=uint8)` raises `OverflowError` on
  the start cast, `arange(0,5,dtype=uint8)` yields `[0,1,2,3,4]` (length 5:
  the unit step converts to `uint8`), and a step that overflows mid-iteration
  truncates (`arange(0,5,300,dtype=uint8)` → `[0]`) — observed against the
  pinned upstream interpreter and consistent with the upstream `ctors.c`
  structure quoted above (safe-ceil length guard, first-two-element dtype
  cast before the typed fill loop). Open gap: float-source provenance (`np.array([3.0])`
  infers `int64` when the compiler boxes integral float literals as
  integers) is a generic numeric issue owned above this module; dtype
  inference is therefore not claimed complete.
- `np.array`/`np.asarray` copy tri-state: default `array` always copies;
  `copy=None`/`asarray` reuse a matching array; `copy=False` reuses only when
  no copy is needed and otherwise raises `ValueError: Unable to avoid copy
  while creating an array as requested.`
- Dtype inference: leaves promote `str > complex128 > float64 > int64 >
  bool`; `[]` stays `float64`; complex numbers ride the `{real, imag}` props
  and must never pass through numeric casts.
- ufunc metadata (`nin`, `nout`, `identity`), `vectorize`, `frompyfunc`
  (object arrays), `fromfunction`, `apply_along_axis`, `apply_over_axes`,
  `emath` branch cuts (`sqrt(-4)` → `2j`), complex `abs` (`hypot`):
  the 581-case run verifies the recorded observations on all seven paths.
- At baseline `np.ndindex`, `np.ndenumerate`, `np.nditer` and `ndarray.flat`
  returned eager lists. The first three now use genuine stateful iterators;
  `nditer` yields zero-dimensional ndarray views. The measured contracts and
  remaining options are recorded below. The subsequent 661-case milestone also
  replaces `ndarray.flat` with a stateful `flatiter`. Generic iterator
  consumption belongs to the compiler owner (coordinator SDK
  1bb21ebfb5ad6ef318de78306dc1af4d516e23c2).

Iterator implementation research (2026-12-16, before the stateful rewrite):

- Rechecked pinned NumPy 2.2.4 `_index_tricks_impl.py` (`ndenumerate`,
  `ndindex`), its BSD-3-Clause license, and the `nditer`/`fromiter` reference.
  The upstream Python classes delegate to NumPy's C iterator engine; that
  engine depends on CPython objects and NumPy's dtype machinery and is not
  a standalone portable C99 kernel. No third-party code is imported.
- Reuse `numpy_index.h`'s row-major coordinate calculation rather than
  maintaining the duplicate in `numpy_callable.h`. Reuse dtype inference,
  broadcasting offsets, ndarray methods and property-backed storage (already
  used by `numpy_io_map.h`) for yielded zero-dimensional views.
- Reuse the established `next` / `{done, value}` / self-returning `__iter__`
  contract from Python/itertools. No frontend or runtime library special case
  is needed. NumPy retains shape validation, advancement, dtype, readonly
  policy and yielded-value semantics; `fromiter(count=...)` must pull only the
  requested number of items, including from an unbounded existing iterator.
- Managed `a889e2d492afc515bedf956f9c12abf30f2b` queries the installed pinned
  2.2.4 reference: `nditer` yields readonly non-owning 0-d arrays whose values
  reflect later parent writes; `base` is the iterator. Empty operand lists
  error; list operands mean multiple operands. Zero-dimensional `ndindex`
  yields one empty tuple and zero-width shapes yield nothing. Negative
  `fromiter` counts below -1 return empty without consuming the iterator.
  Full flag, buffering, casting, layout, nested iteration and flatiter
  behavior remain required implementation/verification work.

The first stateful run (`341653256cd0f1f0376cf62da36b9d4f0e14`) passed
598/598 on six execution paths but Lua rejected a bare discarded property
expression in the new fixture. After correcting that fixture, managed
`8f32b81f03bc04b90bf17b5c3d9c5749fdc4` passed 598/598 on all seven paths,
retaining all 581 previous case IDs and the fixed 605-name inventory
(576 exercised, 29 untested).

The first focused Linux comparison (`3d256141a459fc774eaf88b9d49408fec0ca`)
verified the committed package but exposed a truncated `fromiter` error message
from portable `snprintf` formatting, plus the existing scalar-wrapper gap:
`ndenumerate` returns numeric values rather than dtype-specific NumPy scalar
objects (for example `np.int16`). The message is fixed using shared value/text
operations; the focused value observations now print coordinates and integer
values explicitly. This does not establish NumPy scalar type or repr parity.
The readonly zero-dimensional ndarray view checks remain type/shape/dtype,
parent identity, mutation and error observations, not scalar normalization.

After that correction, managed `7793d5fd1bf875855ffe77d953f70f3b9998`
matches all 44 observations on Linux and Chromium using one Python image
(`e2aae1484555ba213f4ac887b593207eb98f61e7c2ee15b44ba49f28892727b0`).
NumPy `67edec3d3e98d9dd8f695a7e3b0ef2ba069d1016` is pushed, CI not
checked yet; managed `135c77ef962505492d220eeb55f87d0a3acb` rebuilds and
verifies its committed package. Dirty toolchain/Python peer warnings are
retained. This is neither package publication nor deployment.

For the next option wave, pinned `nditer_pywrap.c` was inspected directly:
its Python.h, PyArrayObject and NpyIter dependencies confirm the fit decision
above. Managed `c5fdf59b6f741e74ff18c10bc721c554e17a` records reference
readwrite/writeonly parent writes, C/F/A/K traversal, zero-size rejection and
opt-in, multi-index/C-index state, reset/close, C-style advancement and error
messages. The first 610-case comparison (`0fb272a4c316a892023d5b68bebfeb1fb279`)
passes all 610 on six paths, while Lua rejects the fixture's reserved local
name `end`. That fixture is corrected before the next capture; it is not
reported as a passing Lua run.

The first 624-case capture (`00899285c586a09a6bf537b10c114f919945`) passes
five paths but rejects manual tuple-marker writes in the TypeScript/Lua
fixtures. The fixtures now obtain actual tuples from public ndarray shapes.
Managed `437f1324cd175f6f5eb167fb9ccab8cdddcb` records 624/624 on all
seven paths at `2026-12-16T16:32:35.086Z`, retaining every previous case ID
and the 605-name inventory: 576 exercised, 29 untested. Evidence:
`/tmp/ziran-numpy624-final.json`; base SDK
`20b7c6eac39545dcf653f452a52f6c9b4ff6e399`; frozen imports SHA-256
`08d4b157da4b2e57b645db967ce0e340c2d264662ff8760d8944a563068bd6ed`;
capture SHA-256
`c9a83ec61104c677fd7a675a51de355461b00f14037ec124dec5f46d8395f6fc`.
Before/after artifacts and imports are stable. The capture retains its
original dirty-source metadata; committing afterward does not make it a
clean-source capture.

The option cases exercise readonly/readwrite/writeonly access, parent
mutation, C/F/A/K traversal of current contiguous storage, index metadata,
reset/close/C-style advancement, zero-size opt-in, bounded `fromiter`
consumption and selected error classes/messages. Partial `ndindex` reads
from a shape with 10^18 positions verify no eager allocation for that shape.
Managed `99d26fce5fc530c5651b307a12fa1b9feb54` also matches 68 focused
observations on Linux and Chromium from one Python image, SHA-256
`ea45c18cc25d29461a64a13460f3d1dae0d915adbfd4e4ff7f0e96c5ef1d55d0`.

NumPy `78650046c0951ca7f8a7e076cf5f47ab0432ea2b` is pushed, CI not
checked yet. Managed `fbf274d589c598b737702453db313df475fb` rebuilds and
verifies that committed package, passes both affected imports from all six
frontends (12 cells), and passes all six complete 68-entry Python-library
aggregates. Toolchain/Python-peer dirty warnings remain; nothing is released,
published or installed.

Iterator compatibility remains incomplete: full `flatiter` behavior, NumPy scalar wrappers,
general strided storage, buffering/external loops, nested iteration,
`op_dtypes`/casting/axis mapping, the remaining iterator methods and full
validation/error timing still need implementation and comparisons. Signatures
accept optional parameters beyond the measured subset; that is not evidence
of their behavior. Integer/index conversion edge cases and maximum dimensions
also remain unverified.

- Guards (non-finite `arange` bounds, maximum-size cap) were observed only as
  uncaught-traceback lines; exception message and args text is not observable
  through the frontend drivers, so guard message semantics stay unverified.
  `np.float64(2.5).item` currently raises `TypeError`: an open failure kept
  visible rather than explained away.
- Removed-in-2.0 members (`ndarray.itemset`, `ndarray.newbyteorder`,
  `ndarray.ptp`) stay unimplemented: upstream raises `AttributeError`, and
  they remain open gaps rather than being faked.

## Probes added (existing features only, no denominator change)

### Flat iterator follow-up research (before edits)

Read the tagged BSD-3-Clause C implementation at
https://raw.githubusercontent.com/numpy/numpy/v2.2.4/numpy/_core/src/multiarray/iterators.c
(`iter_subscript`, `iter_ass_subscript`, `iter_array`, `iter_copy`, index/coords
getters), plus the 2.2 `flatiter` and `ndarray.flat` reference pages. The C
implementation depends on Python/NumPy object, dtype-transfer and strided
storage machinery, so it is not a standalone C99 reuse candidate. No upstream
source text is imported. Reuse the existing NumPy stateful cursor, dtype casts,
coordinate calculation, flatten/copy and ndarray storage instead.

Managed `39588b65df730f30f14ad9be3fd6e9b6da66` records pinned 2.2.4
cursor/exhaustion/coords, independent attribute access, base identity, scalar
and advanced indexing, cycling assignment, copy, readonly errors and direct
constructor rejection. Index reads reset state except an empty tuple, which
returns the parent. Advanced writes retain the final selected position;
scalar and slice writes reset. A shared bounded stride plan is proposed for
the duplicated Python buffer/NumPy endpoint logic; no shared edit precedes
coordination. NumPy scalar wrappers and general strided parent layouts remain
separate gaps, regardless of value-level flat iterator comparisons.

The first focused implementation comparison,
`f372e97d0ea3c9147cd1d869f33e7e7e53b3`, matches the scalar/advanced
access, mutation, cursor and error observations on Linux ZX. This precedes
slice work and is not a six-frontend or browser claim. Additional reference
query `5fceac0cbd6adeca94c301c3c986e97ec13d` exited 139 while exploring
empty-tuple assignment; that upstream crash supplies no passing observation.
The follow-up query `79e69cc8e05c76a91764a9df5c9b1374599d` avoids that
crashing operation and records integer-list casting, float-array rejection,
boolean mask length/rank errors and cursor state. No crash behavior is claimed
compatible. Shared implementation now uses coordinated `math/range.h` and
Python `py_slice.h`; NumPy retains assignment cycling and iterator state.

Managed `260420ffcef50d99473ab24db25f9dc3a2cc` matches 105 focused
observations with pinned CPython on Linux ZX and Chromium using one image,
SHA-256 `8c325e594be9647b977af61d66f82a1579b177bb1e4d1b36e38fbf73e9942521`.
The same command's first 661-case frozen run passes both Python paths, but an
older `ndarray.flat` fixture still assumes eager storage, causing comparison
failures on TS/JS/Java and a Lua serializer error. A new C fixture also lacks a
semicolon. Both fixtures are corrected to consume actual iterators/statements;
neither failure is reclassified as a pass.

Managed `f1bf5ade225e10fe028e380cb3bb4ee05276` then passes 661/661 on
all seven paths at `2026-12-16T16:50:18.138Z`. Every prior ID and feature
attribution is retained. The fixed inventory remains 605, with 576 exercised
and 29 untested. Evidence `/tmp/ziran-numpy661-flatiter-final.json` records
base SDK `fb2b3085eef14295ccbb64f5720cec9bbcfa2ef9`, frozen imports SHA-256
`f80035436c88b52a7bf9799b05da6b4a8c5798d1843fe1feff679270a472f327`,
capture SHA-256
`8f0bb3e3551b6c55b5498e4590f4cdd0b249b80b7a093faf1e747921252edbfd`,
and stable before/after imports/artifacts. Dirty-source metadata is retained.

This verifies fresh/self iterators, index/coords/exhaustion, parent identity
and live storage, scalar/list/boolean access, selected shape/rank errors,
assignment state and cycling, copy independence, array conversion aliases,
positive/negative slice bounds and writes. The implementation reuses
`ziran/math` `ee91e0f4dd208b20dad8b264651d2873e937c5dc`'s neutral
range plan and `ziran/python` `59068624fb7e2946194f0e9b7dd22063b7e947fa`'s
index conversion adapter. General strided parent storage, scalar object
wrappers, all dtype/cast/alias/error edge cases and the upstream crash above
remain outside these passing claims. NumPy
`682eb7a36c7a9de2cd9dda0e18964e40a43c5f25` is pushed, CI not checked yet.
Managed `ecb3250d626c98651c53c5f896c0f5300cc2` rebuilds and verifies
the committed package, passes all 12 NumPy/linalg frontend consumer cells and
six 68-entry aggregates, plus formatting and binding checks. Toolchain and
Python-peer dirty warnings remain. The full 408-cell Python-library report
merges those 12 rows, the coordinator's six passing buffer rows, and the six
fresh aggregates; its generator validates current source/module hashes.
No package, site or release was published, and nothing was installed.

- `numpy_types.ts`: array dtype inference, array copy tri-state, arange
  dtype/length (`array`, `arange`).
- `numpy_options.ts`: ufunc metadata and identity kinds, vectorize,
  frompyfunc, fromfunction, apply_along_axis, apply_over_axes, exceptions
  namespace kinds (`ufunc`, `vectorize`, `frompyfunc`,
  `fromfunction`, `apply_along_axis`, `apply_over_axes`, `exceptions`).
  Pinned-upstream identity kinds verified by direct read of the pinned
  interpreter: numeric for `add` 0 / `multiply` 1 (plus `hypot`, `gcd`, the
  bitwise trio, `logaddexp(-2)`), boolean `True`/`False`/`False` for
  `logical_and`/`logical_or`/`logical_xor`, and `None` for the other 86
  ufuncs; all 98 exports now declare these kinds (86 `number | null`,
  3 `boolean`, 9 `number`) and always assign explicit `null` identities.
- `numpy_index.ts`: flatiter, ndenumerate, ndindex, nditer (`flatiter`,
  `ndenumerate`, `ndindex`, `nditer`).
- `numpy_math.ts`: emath branch cuts, complex abs (`emath`, `abs`).

## Remaining gaps (open work, no new exclusions)

The first 581-case six-frontend run, managed command
`9443ee611c02df39cc5b77daa7c92f253533`, is recorded in
`/tmp/ziran-numpy581-all-frontends.json`. Python ZX, Python native and
JavaScript passed 581/581 each. Lua passed 580/581. TypeScript, Java and C
failed to compile the complete driver: missing optional argument declarations
and malformed C calls in the new copy probes prevented comparisons. Its
aggregate result is 0/581, with the original 605-name inventory, 576 names
exercised and 29 untested.

After correcting declarations, C/Java probe calls and explicit-nil copy
handling, managed `a890e1e847da52f8cec6f9401a3a4f01fbb1` recorded
`/tmp/ziran-numpy581-corrected.json`: 580/581 aggregate, six execution paths
passing 581/581 each and TypeScript passing 580/581. The remaining copy
observation exposes TypeScript padding omitted optional arguments at the
generic C99 bound-function boundary. The coordinator independently reproduced
that behavior outside NumPy and owns its compiler fix. No cases were removed.

With generic call-arity and driver escaping fixes in SDK
`f3bccda67f3a3745d416ed62f359a3166b76cc45`, managed
`7707a1ddcb52bf324e6e0047e073cae15e2f` passes 581/581 on every required
backend: six Linux ZX frontends and Python native. The result at
`2026-12-16T15:43:30.624Z` is `/tmp/ziran-numpy581-final.json`, retaining
605 names, 576 exercised and 29 untested. Frozen imports SHA-256:
`bb052b1796def0e39efb5c4333e6271331679dd382da1993769b9f2af53a3ba9`.
Capture SHA-256:
`7f8903b27d5baa5672ba66c18ed88d511e1899becac938b679ec5c229af4c4f8`.
The value-only iteration limitations above remain open despite these passes.

Module `479d30e999fd027e97c97d4d3ec51da57334844b` is pushed; CI was not
checked. Managed `f3db658b74cef89dca9fe513cb2c5f7b3984` rebuilds both
entries from committed NumPy module sources and verifies the staged package
at `/tmp/ziran-numpy-479d30e-staged`. It records local toolchain and Python
peer changes, so the build is not publishable. No package, site or release
was published and no application was installed.

Earlier measurement: the full 580-case run (command
f37e7ea41b74aedc15ce0e8e8c8f13bc849e) passed all 580 cases on both Python
backends and exercised 576/605 features, leaving 29 untested — c_, char, core,
ctypeslib, dtypes, f2py, get_include, index_exp, info, lib, ma, mgrid,
nested_iters, ogrid, random, r_, rec, recarray, record, s_, show_config,
show_runtime, strings, test, testing, typing, ndarray.itemset,
ndarray.newbyteorder, ndarray.ptp. The 12 newly covered features
(apply_along_axis, apply_over_axes, emath, exceptions, flatiter, fromfunction,
frompyfunc, ndenumerate, ndindex, nditer, ufunc, vectorize) were exercised
by that run. The later 581-case result above verifies the typed-ufunc identity
declarations and emath invoke fixes across all seven required paths.
Largest real implementation gaps: random
(MT19937/SeedSequence), char/strings, ma, rec/recarray/record, dtypes
namespace (`Float64DType` classes), mgrid/ogrid/r_/c_/s_/index_exp subscript
helpers, nested_iters, show_config/show_runtime/get_include/info (platform
introspection), test/testing/typing/f2py/ctypeslib namespaces, plus the open
float-source provenance and `scalar.item` failures noted above. None are
excluded from the denominator.
