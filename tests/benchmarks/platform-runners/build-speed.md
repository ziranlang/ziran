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

Keep compiler, runtime, NDK and app inputs fixed when comparing scheduler/cache
changes. A generator or dependency-build implementation comparison must identify
its changed source separately. Record actual cold/warm states for native
objects, dependency profiles and ThinLTO, including any coordinated cache clearing.
Verify both native libraries, portable image identity, behavior and Linux builds.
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
  of stable inputs.

The source-stable `generator-regions-production-flags` journal record passed
x86 execution at `-O2` and `-Os`, with and without ThinLTO, and real NDK ARMv7
and ARM64 API 21 shared links at `-Os` with ThinLTO. The synthetic input has
19 regions, a largest function of 422 LLVM lines and a largest block of 387.
These are correctness gates, not Diary build timings.

The full Diary function/block-size, behavior and timing gates remain pending
the new canonical image and shared build slot. Keep full optimization and ThinLTO;
remove the large-function development optimization bypass only after those
production gates pass.
