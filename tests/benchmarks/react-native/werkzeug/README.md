# Shared Werkzeug screens on Android

Each pair runs the same TSX screen and TypeScript model in two development packages. React Native 0.88.1 runs Hermes and Fabric. Metro maps `@mui/material` to the React Native controls and styles in `material.tsx`. This adapter implements the props used by the shared screens. ZX uses the Ziran React and Material modules. These comparisons measure the specified interactions and layouts. They cannot establish complete React Native or Material UI compatibility.

| Tool | Shared implementation | Captures |
| --- | --- | --- |
| Calculator | Werkzeug `Calculator.tsx` and `arithmetic.ts` | Basic and Scientific |
| Task Manager | Task Manager `TaskManager.tsx`, `mobile.ts`, `model.ts` and Android `TaskManager.java` | Processes, Performance, Apps and return to Processes |
| Clock | Clock `Clock.tsx`, stopwatch, calendar time, world time and model | Clock, Alarm, Timer, Stopwatch, running, stopped and reset |

Calculator and Clock start with fresh, isolated state. The Clock comparison omits persistent storage and OS alerts. Task Manager uses live data through `TurboModuleRegistry` on React Native and the service in `monitor.ts` on ZX. Process counts, order and memory can differ between samples.

## Build and compare

The optional Clock comparison needs the independent Clock source at `../../kryon/clock`. The Clock repository is not included in this SDK revision. For an individual tool, pass its name to both `build.sh` and `compare.py --tool`. The `all` option requires all three pairs of APKs.

Use the [Android benchmark dependencies](../README.md), Python with Pillow, ImageMagick and Tesseract for PID recognition. Run from the SDK root after `make -C ../../waozi/werkzeug setup`. The build type-checks the copied sources and writes development-signed APKs for armeabi-v7a under `../../waozi/werkzeug/build`. Set `WERK_REFERENCE_CACHE` for npm and Gradle projects.

```sh
dir=tests/benchmarks/react-native/werkzeug
for tool in calculator taskmgr clock; do "$dir/build.sh" "$tool" || exit 1; done
ANDROID_SERIAL=DEVICE_ID python3 -B "$dir/compare.py" \
  --tool all --output /tmp/werkzeug-phone
```

The run expects an unlocked Moto e6 play in portrait at 720 × 1560 and 280 dpi. It installs and retains the pairs under `org.ziranlang.werkzeug` with suffixes `.react` and `.zx`, adding `.taskmgr` or `.clock` before the suffix for those tools. Both Task Manager packages receive DUMP and Usage Access for process inspection. The scripts verify installed hashes and check app focus before input.

React Native appears on the left and ZX on the right. Each `comparison.json` records the selected tabs and mean absolute RGB difference outside the system bars. The script also verifies stopwatch controls, elapsed time changes and reset. Inspect the paired images for visual differences.

## Timing

```sh
ANDROID_SERIAL=DEVICE_ID python3 -B "$dir/benchmark.py" \
  --tool taskmgr --output /tmp/taskmgr-measurements
```

Choose `calculator`, `taskmgr` or `clock`. The benchmark alternates cold launch order, samples PSS after six seconds for Task Manager or two seconds otherwise, and measures `gfxinfo` frames during four actions. The frame summary is the median of per-run 50th percentiles. Renderers can submit different numbers of frames. This is separate from touch-to-display latency. Inspect the paired result images and `measurements.json` for the sum of 2 and 3, descending PIDs or stopwatch reset.
