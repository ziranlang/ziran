# LÖVE versus ZX

For Waozi apps, the `--platform windows --wine` run satisfies Windows verification. Keep `execution: "wine"` in the report. A separate Windows machine is unnecessary.

Run from the repository root with Git, Python 3.10+, the current Ziran checkout and its LÖVE and audio modules. The Linux launcher uses a private Xvfb display and requires `xvfb-run` and `xauth`. Build one target at a time on an otherwise idle machine. Use a fresh output path so an interrupted run cannot be confused with a previous report.

```sh
export MAKEFLAGS=-j1 EMCC_CORES=1
tests/benchmarks/love/run --platform linux --output /tmp/love-benchmarks-linux.json
tests/benchmarks/love/run --platform web --output /tmp/love-benchmarks-web.json
tests/benchmarks/love/run --platform android --serial "$ANDROID_SERIAL" --output /tmp/love-benchmarks-android.json
tests/benchmarks/love/run --platform windows --wine --output /tmp/love-benchmarks-windows-wine.json
```

## Optional native Windows measurement

For native Windows, use Python 3.11+ in a dedicated Windows test session. Set `ZIRAN_CLANG`, `ZIRAN_WINDOWS_CC` and `ZIRAN_WINDOWS_PKG_CONFIG` to the actual executables so the input check can hash them alongside `build/ziran-compile.exe`. Use a fresh output directory outside the checkout. Discard the comparison if any command fails or any input changes.

```powershell
$out = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid()))
python -B tests/benchmarks/page_inputs.py love --target windows --output "$out/before.json"
if ($LASTEXITCODE) { throw 'Cannot verify Windows inputs' }
python -B tests/benchmarks/love/run.py --platform windows --output "$out/love-benchmarks-windows.json"
if ($LASTEXITCODE) { throw 'Windows benchmark failed' }
python -B tests/benchmarks/page_inputs.py love --target windows --before "$out/before.json" --output "$out/after.json"
if ($LASTEXITCODE) { throw 'Windows input verification failed' }
```

## Runtimes and prerequisites

The driver puts the unchanged `main.lua` at the root of a deterministic `comparison.love` archive. It builds ZX from the same source using the production target for each platform. Downloads go into the temporary run directory and must match the pinned SHA-256 digests, including when supplied locally.

- **Linux** requires stock LÖVE 11.5 on `PATH` or in `LOVE`, Mesa and the normal native build dependencies. The driver runs the archive with LÖVE and the `.zx` image with `./ziran run`. Both processes use llvmpipe with two worker threads, null audio output and fresh save directories.
- **Web** requires the Ziran Emscripten toolchain, Node, the repository's `playwright-core` dependency and Chromium on `PATH` or in `CHROMIUM`. Set `LOVE_JS` to a directory with the pinned [LÖVE.js 11.5 release files](https://github.com/Davidobot/love.js/tree/c4f04e185033a7c9fbefa9be3bec88c41a90421b/src/release) for offline use. The driver serves the archive and the `--target web` export over an isolated loopback origin. Each launch gets a clean Chromium profile with SwiftShader. The player uses WebGL 1 and ZX uses WebGL 2. Both runtimes copy canvas readback into an RGBA8 ImageData through the public `paste` API, converting packed RGBA4 pixels on WebGL 1 before the complete byte comparison. Because Chromium's cross-origin-isolated timer ticks in 5 µs steps, `Numeric loop` runs a fixed 64-call batch per timed sample on both runtimes under WebGL, checks every call's result after timing, normalizes the duration per call and notes the batch in its workload description.
- **Android** requires a Linux build host with the SDK, NDK, Java, ADB and prerequisites for `sh android/build.sh build`. Use an awake, unlocked ARMv7 or ARM64 development phone and specify its ADB serial. `LOVE_ANDROID_APK` can point to the [LÖVE 11.5 embed APK without recording](https://github.com/love2d/love-android/releases/tag/11.5). The harness keeps its DEX, resources and native libraries, replaces the launcher manifest for a private debug package, and mounts `comparison.love` from the APK's assets. ZX uses its production Android LÖVE activity. The driver refuses pre-existing `org.ziranlang.benchmarks.lovestock` and `org.ziranlang.benchmarks.lovezx` packages or retained data. It installs both debug APKs, reads the results from app-private storage with `run-as`, then uninstalls only the packages it installed. The report records the model and ABI and omits the serial.
- **Windows** requires the [Windows SDK tools](../../../docs/windows.md), Clang selected by `ZIRAN_CLANG`, a native GCC selected by `ZIRAN_WINDOWS_CC`, `ZIRAN_WINDOWS_PKG_CONFIG` pointing to the Windows package resolver, and the provider's UCRT64 dependencies and DLLs on `PATH`. Use a fresh user profile with no `LOVE/ziran-love-benchmark` save. `LOVE_WINDOWS_ZIP` can point to the [LÖVE 11.5 Win64 ZIP](https://github.com/love2d/love/releases/tag/11.5). The driver runs `lovec.exe` and a Windows executable built from the `.zx` image.
- **Wine** is a separate compatibility measurement on Linux. It requires Python 3.11+, Wine with Win64 support, Mesa, `curl`, `tar`, `dpkg-deb`, `pkg-config` and the Shovey checkout in `../../waozi/shovey` for its pinned cross-compiler and UCRT64 dependency resolver. Both Windows binaries run in one disposable Wine prefix. Keep the `-windows-wine.json` suffix and `execution: "wine"` metadata. It cannot establish native Windows performance.

## Reading a run

Each of four pairs starts two fresh processes in sequence, alternating which runtime starts first. Each process warms up every workload twice and times five batches with `love.timer.getTime`. Every invocation checks its result. A complete error-free run has 24 workloads and 960 timed samples. The driver rejects incomplete or inconsistent runs. A completed run with failed assertions preserves the errors in JSON and exits nonzero. Any failed batch disqualifies that workload from a speed comparison.

Times cover work inside the Lua function, including object creation and internal checks. The final comparison against the expected result occurs after timing; batched WebGL workloads verify every call's result after timing and report normalized per-call durations. Graphics include full 256 × 256 canvas readback and an RGBA8 image copy at unit DPI scale. This copy runs on every runtime and its conversion cost is included. Every output byte is checked; the black and white fixtures are exactly representable in both RGBA4 and RGBA8. Audio tests operate on PCM in memory. File operations use each runtime's save filesystem without a forced sync. Timings omit build, launch, display refresh and audio playback. Browser storage, phone storage and desktop filesystems have different costs. Inspect raw samples and compare within a platform.

Review the platform, runtime details, hashes, raw samples and errors before copying a measured report into `website/site/assets/love-benchmarks-<platform>.json`. The website selects reports through `website/site/assets/benchmark-platforms.json`. Keep unmeasured platforms explicit and preserve the legacy report. Follow the site verification steps in [website/site/README.md](../../../website/site/README.md).

## Phase diagnostics

Use `python3 -B tests/benchmarks/love/render_phases.py --serial "$ANDROID_SERIAL" --output "$out/phases.json"` with the same device and build prerequisites. For Linux, Windows under Wine or web, use the same private display as the score runner with `--platform linux`, `--platform wine` or `--platform web`. Capture `page_inputs.py love --target android|linux|wine|web` for the selected target before and after each run and reject any changed inputs.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
    HARMONY_DESKTOP_RECOVERY=0 tools/private-display python3 -B tests/benchmarks/love/render_phases.py \
    --platform linux --output "$out/linux-phases.json"
```

The diagnostic adds clock reads to the current `main.lua` in memory and packages the instrumented game for both players. The normal runner verifies all 24 workloads in each process. After two warmups, `columns` identifies the phase timings for each workload. Entity updates separate construction, movement and summation. Dialogue assembly separates table filling and concatenation. Rigid bodies and contact detection separate construction, the first physics step, all remaining steps together (119 or 59), result checks and world destruction. The first step includes initial contact discovery. Image copying separates source creation, target allocation, tile pasting and byte extraction. Four rendering workloads record times in frame order. Each player contributes four pairs of five samples. Each scrolling sample contains eight frames and the other samples contain one frame each. The `read` interval includes any outstanding GPU work at readback. The extra scrolling intervals cover construction of one row, construction of the expected frame and comparison of all bytes. Logging happens after the last workload. Use a separate uninstrumented run for scores.
