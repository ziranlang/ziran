# Packaged Android image loading

Run `make -j1 build/libzx.a build/ziran-compile`, then
`python3 tests/android/packaged-image.py` through `desktop_run` in the canonical
Ziran checkout. This builds a small portable fixture and links the actual
host loading helper and runtime. It does not emit app LLVM or build an APK.
The asset-manager double unmaps its buffer at close, so a read of the image after
the runtime released it crashes the test.
Use `--execution aot` for the explicit compiler-landing correctness gate, which
emits LLVM and checks real native binding and interpreter execution.
Pass `--ndk /path/to/android-ndk` to also compile the complete host into API 21
ARM64 and ARMv7 objects in AOT, timed AOT, bundled-app runner and document-runner
modes. Symbol checks confirm only AOT calls native binding, both packaged modes
load assets, and no clock/log calls remain when disabled.

## When the image is checked

An installed app reads its image in place, from the APK, where it is stored
uncompressed. Only the image inside an app's own signed package is loaded this way:

- While loading, the host checks everything that concerns more than one function:
  sizes, tables, references, types, signatures, resources and start-up code.
- Each function body is checked before its first call. A damaged function stops the
  app with the same error as before, but at that call and not at the start.
- `android/build.sh` checks the whole image and refuses to package a damaged one, so
  only damage after signing can get that far.
- A refused function is refused again at every call and on every thread.

Images from anywhere else, such as opened documents, still go through `zx_load`,
which checks every body first. `python3 tests/zx-image/first-call.py` damages an
image at every byte and requires the same verdict from both ways, under
AddressSanitizer, and races first calls under ThreadSanitizer.

`AAsset_getBuffer` borrows Android's asset storage until `AAsset_close`. The runtime
closes the asset when it is disposed. A missing buffer fails explicitly.

For device measurements, set `ZIRAN_ANDROID_STARTUP_TIMING=1` when running
`android/build.sh` with `ZIRAN_ANDROID_EXECUTION=aot` on a packaged app.
The Android host emits five
`ZXStartup` info log records: `asset_buffer`, `image_validate_decode`,
`native_bind`, `host_prepare`, and `initialize`, each with `phase_ms` and
`total_ms` from the start of native runtime initialization. Disabled builds
make no timing calls. The runner build does not emit these records.
Phase times include the preceding log call's small overhead; totals include
locale/data-directory setup and all native host preparation, but exclude Java
startup, the first view/frame, and APK installation.

For a controlled A/B, instrument the baseline with the same timing markers,
keep the image, compiler/native bodies, packaging, other changes and device
conditions identical, and have the device owner collect `ZXStartup:I` records
for repeated fresh process launches, alternating versions. Compare medians and
spread for buffer acquisition, validation and total initialization separately;
record APK identity and whether filesystem caches are warm. Desktop checks alone cannot establish a device latency improvement.
