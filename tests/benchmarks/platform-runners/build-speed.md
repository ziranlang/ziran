# Diary native build speed

The target is a standard optimized Diary Android build for `armeabi-v7a` and
`arm64-v8a` in about 4–5 minutes after an app-only code change, with a large cold
build reduction. Full Diary before/after results are pending the shared host
window. The focused checks below do not establish the 10× target.

## Reference

[build-speed-reference.json](build-speed-reference.json) retains the original
command and the desktop command's integer-second start and finish timestamps.
Run `28f4a4661bcb400ce68960ad20f6d5586393` took 2,770 seconds, exited successfully,
and packaged image
`647c2df62eb2f89eddc625224cdf88042e896262dc3e42adc6b949e8798e7d8d`.
Its command explicitly set both `MAKEFLAGS=-j1` and `ZIRAN_ANDROID_JOBS=1`.
The reference's SDK/app identities were inspected after the build; sources were
not frozen. It has no recorded phase timings or memory peak.

The current compiler rejects that exact image before LLVM generation:
`ZX01 invalid builtin at byte 2874529`. Window 4 retired the image's builtin
IDs. The source-stable failed command is retained under
`diary-reference-current-compiler-compatibility` in `build-speed.jsonl`.
The original image is preserved locally as `diary-reference.zx`, with its
original digest. The 2,770 seconds is historical evidence, not the denominator
for a current same-image speedup claim.

The same JSON also records a focused global-lock check: two already-complete
OpenSSL ABI profiles both waited in `locks_lock_inode_wait` while the global
archive/build lock was held for 0.3 seconds. That check diagnoses contention;
its elapsed time is not an app build measurement.

## Matched current-source comparison

The coordinated Diary update will generate one full-featured canonical image
from current sources and freeze its digest. Use those exact bytes for committed
pipeline and draft builds, with full optimization and both ABIs. Record the
committed pipeline's original serial settings separately from its default job
settings. Measure cold builds and a real app-only edit; distinguish an unchanged
repeat from that edit. Share the initial cold APK build with the update lane.

For that shared control/update build, call the SDK Android script directly on
the frozen `../waozi/diary/build/diary.zx`. The Diary wrapper rebuilds the image
and currently defaults to version code 7, below the installed version 9. The
agreed control APK uses these inputs, with worker settings recorded separately:

```sh
env ZIRAN_ANDROID_MANIFEST=../waozi/diary/android/AndroidManifest.xml \
    ZIRAN_ANDROID_PACKAGE=xyz.waozi.diary ZIRAN_ANDROID_VERSION_CODE=10 \
    ZIRAN_ANDROID_APK=../waozi/diary/build/diary.apk \
    ZIRAN_ANDROID_SIGNING=debug ZIRAN_ANDROID_EDITION=standard \
    ZIRAN_ANDROID_OPTIMIZATION=-Os \
    ZIRAN_ANDROID_ABIS='armeabi-v7a arm64-v8a' \
    android/build.sh build ../waozi/diary/build/diary.zx
```

The SDK stages Diary's launcher icon without extra wrapper assets. Preserve the
existing signing key. Hand the exact APK path, digest and raw build journal to
the platform lane for its certificate comparison and data-preserving update;
stop on an identity mismatch. This measurement lane does not install it. An
actual exclusive slot grant is still required before generating the image,
reversing owned hunks or starting any build.

Keep compiler, runtime, NDK and app inputs fixed when comparing scheduler/cache
changes. A generator or dependency-build implementation comparison must identify
its changed source separately. Record actual cold/warm states for native
objects, dependency profiles and ThinLTO, including any coordinated cache clearing.
Verify both native libraries, portable image identity, behavior and Linux builds.
Measure generated LLVM function and block maxima with
`python3 src/compiler/tools/native-ir-size.py app.ll` for the monolithic arm,
and `python3 src/compiler/tools/native-ir-size.py --units BUILD_DIRECTORY` for
the module arm. The module scan reads the entire emitted manifest; inspecting
only its binding `app.ll` would omit the actual function bodies.
Do not infer a measured 10× gain from the incompatible historical image or from
different worker settings alone.

The refreshed compiler executable already includes the uncommitted bounded-region
generator. Its commit label alone cannot identify a committed-generator control.
The approved control is HEAD for all build-path hunks owned by this lane or its
generator helper, plus other lanes' untouched drafts, listed by file and held
constant. This covers the generator, Android script, PNG builder, dependency
helper, cache helper and any other owned build-path changes. Commit `7990231`
remains part of HEAD. Build the control freshly in the canonical build directory,
then add the owned changes back by group: generator alone under a fixed script,
then script, cache and locks with the generator fixed. Record exact source and
executable hashes for every arm. Unused candidate-only helper files must not be
executed by the control.
The coordinated reversal is allowed only in the exclusive measurement window:
save the exact owned diff under `/mnt/storage/Recovery/ziran/build10x-window/`,
record its SHA-256, notify the generator helper before and after, and verify the
restored diff matches that digest immediately after the control. Other lanes'
hunks remain intact throughout.

## Capture

Run builds through `desktop_run` in the canonical SDK checkout, using its normal
`build` directory and the same Diary image, manifest, package, instrumentation,
optimization, compression and ABIs. Preserve the original image digest. Record
changed-input builds separately, including the exact input digest and what
changed. Distinguish an unchanged repeat from an app-only edit.

Use `build-speed.py --label LABEL`, repeated `--source REPOSITORY` arguments,
`--input FILE` for the image and relevant untracked implementation files, and
`--artifact FILE` for each output. Place the plain build command after `--`.
Pass each native-object, dependency-profile and per-ABI ThinLTO directory with
`--cache DIRECTORY`. Before/after snapshots retain existence, regular-file counts,
logical/allocated bytes, suffix counts and a digest of relative filenames. These
do not prove a cache hit; use the compiler's compiled/reused counts and actual
link phases as well. Snapshot collection is outside the measured build window.
Set `ZIRAN_BUILD_TIMINGS=1` for per-ABI dependency, object and link timings plus
compiled/reused object counts. Remove explicit worker caps for the managed
parallel run and retain the selected budget in the journal. Record whether
native-object, dependency and ThinLTO caches are cold or warm; cache states are
separate dimensions.

The default journal is `build-speed.jsonl` in this benchmark directory. It
streams raw child output and process-tree RSS/cgroup memory samples, records
wall and CPU time, fingerprints tracked source changes and explicit inputs
before and after, and hashes outputs. It rejects failed commands, missing
outputs, unchanged output file metadata and source/input drift. Output timestamps
and inode numbers retain the freshness evidence. Rebuild and inspect both native libraries and the packaged
image; an existing APK's presence is insufficient.

## Focused checks

- `tests/android/object-cache.py`: real NDK ARMv7 and ARM64 ThinLTO cache reuse,
  flag/header/ABI/compiler invalidation, independent fresh-codegen comparisons,
  remapped dependency headers, preserved runtime strings/unmapped debug paths,
  concurrent compile-once, entry-prelude routing and failed-preprocessor handling. Adding realistic
  app-specific SQLite and package-cache paths reproduced a cache miss before
  the virtual-root key fix.
- `tests/android/build-scheduling.py`: production ABI dispatcher overlap, job
  admission, odd budgets, serial operation, validation and failure joining.
- `tests/compiler/native_cache.py` and `tests/compiler/build_jobs.py`: Linux
  dependency reuse across service-prelude changes and managed CPU/memory limits.
- `tests/compiler/build_measurement.py`: real output/allocation capture, child
  failures, stale-output rejection, rejection of changed inputs and acceptance
  of stable inputs. A tracked output journal is explicitly excluded from source
  fingerprints; an unrelated tracked source edit still invalidates the capture.
- `tests/compiler/native_units.py`: production module emission with unchanged
  dependency LLVM across image-index relocation, dependency/flag invalidation,
  corrupt-bitcode repair, failed compilation preserving output, scalar and
  managed direct calls, typed globals, bounded regions and duplicate identities.
  Execute native full-ThinLTO links and link both actual NDK ABIs; compare cache
  hits with fresh compilation byte-for-byte.

The source-stable `generator-regions-production-flags` journal record passed
x86 execution at `-O2` and `-Os`, with and without ThinLTO, and real NDK ARMv7
and ARM64 API 21 shared links at `-Os` with ThinLTO. The synthetic input has
19 regions, a largest function of 422 LLVM lines and a largest block of 387.
These are correctness gates, not Diary build timings.

The source-stable `native-module-units-production-flags` record passes the
module-unit suite above in 17.827 seconds, with a sampled aggregate process RSS
peak of 231,882,752 bytes and largest child RSS of 126,360 KiB. The intentional
invalid-LLVM diagnostic verifies that compilation failures preserve the previous
output. This is a synthetic correctness run, not an application speedup result.
Normal Android and Linux callers stay unchanged pending the separate full Diary
module-unit arm. The matched cold, warm and app-only-change measurements also
cover Entity and desktop Linux in the coordinated integration window.

A separate production-emitter counterexample confirms the typed path remains
unbounded: 2,305 typed operations emit a 4,627-line function and a 4,614-line
block; 10,005 operations emit a 20,027-line function and a 20,014-line block.
The reference JSON retains both structural samples and their command receipt.
This does not establish build cost: the fixture's repeated moves may optimize
away. It establishes that the current managed splitter cannot prove a bound
for all generated functions. Typed-preserving splitting is still pending.

A full-ThinLTO backend check exposed an additional invalidation source: every
dependency imported constants from the single image-wide binding module. An
app constant edit preserved dependency bitcode but recreated all three backend
entries (cold/edit/unchanged: 3/3/0). The unapplied per-module binding candidate
passes optimized execution and backend reuse checks: Linux creates 5/2/0 new
entries and each Android ABI creates 6/3/0. NDK llvm-nm identifies the unchanged
dependency backend only in the cold link. More binding units, plus Android's
runtime unit, explain the cold counts. These are correctness checks rather than
build timings. Image-index relocation can still alter module bindings; this
does not establish backend reuse for every app edit. The reference JSON records
the control and full candidate-suite receipts and exact unapplied patch hashes.
The source-stable journal capture of that suite took 31.502 seconds, with a
sampled aggregate process RSS peak of 236,711,936 bytes. This measures the
correctness suite, including compiles and links, rather than a Diary build.

Opcode counts alone also fail to bound expanded typed regions: a 64-argument
direct-call fixture passed optimized execution and both NDK links while emitting
an 8,528-line helper and an 8,449-line block. The generator extension must budget
actual emitted size, including arguments/prologues, and bound dispatcher code.

The scalar leaf fast path is a third independent unbounded emitter: 10,005
operations produce a 10,024-line scalar function with a 9,999-line leaf block,
even with managed splitting present. The source-stable structural-only receipt
is recorded in the reference JSON and raw journal. Oversized scalar leaves need
bounded unboxed lowering while the existing small-leaf fast path stays intact.

The full Diary function/block-size, behavior and timing gates remain pending
the new canonical image and shared build slot. Keep full optimization and ThinLTO;
remove the large-function development optimization bypass only after those
production gates pass.

The compact-dispatch and portable-stream candidate passed its scalar and managed
optimized execution/link checks with stable inputs. Completed dense ARMv7-only
cap comparisons expose an important tradeoff: the provisional 768-line budget
took 28.717 seconds to compile/link and produced 2,437,172 bytes; a 2048-line budget
took 5.963 seconds and produced 154,796 bytes, with a largest function of 1,070
lines and a largest block of 991.
These are synthetic full-optimization ThinLTO links, not Diary timings or Android
execution. The reference JSON retains both cases, patch digests and memory peaks.
Avoid choosing tiny regions solely to satisfy an arbitrary structural assertion.

A combined binding/bounded-generator fixture command passed all execution and
backend assertions, but its capture rejected timing because compiler HEAD
advanced during the run. The new 4,096-argument cross-unit case was added after
that run and remains pending the final integrated generator check.
