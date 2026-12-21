# Packaged Android image loading

Run `make -j1 build/libzx.a build/ziran-compile`, then
`python3 tests/android/packaged-image.py` through `desktop_run` in the canonical
Ziran checkout. This builds a small portable fixture and links the actual
host loading helper and runtime. It does not emit app LLVM or build an APK.
The asset-manager double unmaps its buffer at close, before running the fixture,
to detect accidental borrowing beyond the eager load.
Use `--execution aot` for the explicit compiler-landing correctness gate, which
emits LLVM and checks real native binding and interpreter execution.
Pass `--ndk /path/to/android-ndk` to also compile the complete host into API 21
ARM64 and ARMv7 objects in AOT, timed AOT, bundled-app runner and document-runner
modes. Symbol checks confirm only AOT calls native binding, both packaged modes
load assets, and no clock/log calls remain when disabled.

`AAsset_getBuffer` borrows Android's asset storage until `AAsset_close`.
Android may itself allocate/decompress compressed assets; this change removes
the additional host allocation and `AAsset_read` copy, not all asset allocation.
No packaging changes are needed. A missing buffer fails explicitly.

The current resident loader skips cold function bodies, including semantic
validation, until first call (`zx-runtime/src/zx/read01.h`, `skip_body01`).
It therefore cannot preserve full-image validation before binding. The host
keeps `zx_load`, which owns decoded bodies and resource payloads on return;
the borrowed asset is closed then, before native binding. No asset or Java
manager reference needs to survive to runtime disposal with this eager path.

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
