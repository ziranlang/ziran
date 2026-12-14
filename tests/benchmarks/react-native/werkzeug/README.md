# Shared Werkzeug screens on Android

The two applications use the same `Calculator.tsx` and `arithmetic.ts` from Werkzeug. The reference build runs React Native 0.88.1 with Hermes and the new architecture. Metro resolves `@mui/material` to the five React Native components in `material.tsx`. This adapter covers the props and styles used here. It does not run the DOM version of Material UI. ZX uses the Ziran React and Material modules. Both isolated entries start a fresh calculator session. The Werkzeug host handles saved settings separately.

Use the [Android benchmark dependencies](../README.md), ImageMagick, an x86_64 Android emulator profile and KVM. Run from the SDK root after setting up Werkzeug. The build produces two development-signed APKs for x86_64 and armeabi-v7a under `apps/waozi/werkzeug/build`.

```sh
dir=tests/benchmarks/react-native/werkzeug
"$dir/build.sh"
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 xvfb-run -a python3 "$dir/compare.py" \
  --avd werk-test --output /tmp/werkzeug-emulators
```

The comparison starts two temporary Android profiles in the APK build directory using the named AVD's `config.ini` on ports 5576 and 5578. It captures Basic and Scientific modes at 720 × 1560 and 320 dpi, then stops both emulators. React Native is on the left and ZX is on the right. Compare the screenshots visually.

For the separate phone benchmark, connect an unlocked Moto e6 play in portrait at 720 × 1560 and 280 dpi. This installs or replaces `org.ziranlang.werkzeug.react` and `org.ziranlang.werkzeug.zx` and leaves them installed. The script verifies both APK hashes, alternates app order, forces fresh processes and checks focus before each tap.

```sh
ANDROID_SERIAL=DEVICE_ID python3 -B "$dir/benchmark.py" --output /tmp/werkzeug-phone
```

Inspect `sum-*.png` for the expected result of 5 on both sides. `measurements.json` records Android activity launch time, PSS after a two-second wait, and Android `gfxinfo` frames during `2 + 3 =`. The frame statistic is the median of per-run 50th percentiles. Each renderer can submit a different number of frames. These timings do not measure touch-to-display latency or establish compatibility for other screens.

## Task Manager

The two development packages run the same `TaskManager.tsx`, `mobile.ts`, `model.ts` and Android `TaskManager.java` provider. The native reference registers the provider through a React package and resolves it with `TurboModuleRegistry`. Ziran binds the service in `monitor.ts`. Metro maps the seven MUI widgets used here to React Native primitives in `taskmgr/material.tsx`. Both references type-check the copied sources before Gradle builds the APK. Set `WERK_REFERENCE_CACHE` to place the npm and Gradle projects outside the default user cache.

```sh
"$dir/build.sh" taskmgr
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 xvfb-run -a python3 -B "$dir/compare.py" \
  --tool taskmgr --avd werk-test --output /tmp/taskmgr-emulators
ANDROID_SERIAL=DEVICE_ID python3 -B "$dir/compare.py" \
  --tool taskmgr --phone --output /tmp/taskmgr-phone
ANDROID_SERIAL=DEVICE_ID python3 -B "$dir/benchmark.py" \
  --tool taskmgr --output /tmp/taskmgr-measurements
```

These commands install `org.ziranlang.werkzeug.taskmgr.react` and `org.ziranlang.werkzeug.taskmgr.zx` on the selected target, verify their hashes and grant DUMP and Usage Access for process inspection. Both packages stay installed on the phone with those grants. The comparison captures Processes, Performance, Apps and the return to Processes. Samples come from the live device, so counts, order and memory values can differ. The benchmark waits six seconds after each cold launch before sampling memory, visits Performance and Apps, returns to Processes and sorts by PID. Inspect `pid-*.png` for descending PIDs.

## Live comparison

Run `python3 -B "$dir/live.py" --tool taskmgr` or `python3 -B "$dir/live.py" --tool calculator` from a graphical session with Python Tk installed. The window opens once both private emulators boot and install the verified packages. Click or drag either image to send the same screen coordinates to both emulators. Uncheck **Mirror gestures** for independent control. Use **Reopen both** or F5 to return from Android Home or another activity without reinstalling the apps. Close the window to stop both emulators. The viewer samples Android screenshots over ADB, so use the phone benchmark for timing.
