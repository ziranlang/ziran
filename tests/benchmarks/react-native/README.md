# React Native versus ZX on Android

From the Ziran checkout, choose an unlocked Android development phone with USB debugging, Android 8 or newer and at least 288 dp of usable width and height. Keep it unlocked, in portrait, and leave the benchmark in the foreground.

```sh
ANDROID_SERIAL=DEVICE_ID python3 tests/benchmarks/react-native/run.py --output /tmp/react-native-benchmarks.json
```

Use Linux, Python 3.10+, Node.js 22.13+ with npm, JDK 17, the [Ziran Android build dependencies](../../../android/), `adb` on `PATH`, an Android SDK with `platforms/android-37.0`, build tools 37.0.0, NDK 28.2.13676358 and a standard `~/.android/debug.keystore`. Set `ANDROID_HOME` if the SDK is outside `~/Android/Sdk`. The build downloads the React Native Community template 0.88.1, npm packages and Gradle dependencies. It builds only the phone’s primary ABI. Allow several GB for the build and caches.

Both apps use `grid.ts` to render a 12 × 12 grid of 24 dp cells. The React Native app uses `View` and `useState` in a release build with Hermes. The ZX app uses `div` and a signal in Ziran’s Android runner. Both apps disable debugging. The same development key signs the apps and instrumentation. Only the four `org.ziranlang.grid.*` packages are installed. The runner refuses an existing installation and uninstalls its packages on exit.

For each pattern, `GridProbe.java` dispatches a synthetic down/up pair to the activity and polls `PixelCopy` on the activity’s grid until all 144 center colors match an independent expectation. The grid is read from the app’s renderer `SurfaceView` when it draws into one, because a window surface alone never contains `SurfaceView` content. The timer covers main-thread dispatch, scheduling, drawing, readback and checking. It excludes startup, physical touchscreen latency and the separate, verified reset tap. A missing frame or wrong grid stops the benchmark.

Four pairs of fresh app processes alternate the starting app. Each process runs two warmups and five timed taps for each pattern. Compare the median of the 20 timings per app and pattern. Device load, temperature and display refresh can all affect the result. The report contains the device model, OS, ABI, runtime versions, input and APK hashes and individual timings. It omits the serial number.
