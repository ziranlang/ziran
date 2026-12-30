# Service content providers and receivers

An Android service descriptor may declare `providers`, an array of objects with
`name`, `authorities`, `exported` and `grantUriPermissions`. Names are fully
qualified Java classes (including nested `$` classes); flags are JSON booleans.

```json
{"name":"com.ziran.modules.Print$PdfProvider","authorities":"${applicationId}.ziran.print","exported":false,"grantUriPermissions":true}
```

The authority may contain `${applicationId}`, resolved using the final Android
package override. The compiler emits selected declarations to
`services.providers`; the Android build merges them into the application
manifest. Identical declarations are deduplicated. Conflicting app-owned
provider classes or authorities fail the build instead of being overwritten.
Additional attributes on an identical app-owned provider are preserved.

An Android service descriptor may also declare `receivers`, an array of objects
with `name`, `exported` and optional `actions`:

```json
{"name":"com.ziran.modules.BootReceiver","exported":true,"actions":["android.intent.action.BOOT_COMPLETED"]}
```

They reach the manifest the same way through `services.receivers`, so an app
does not declare them. If it does, actions it lacks are added; a different
`exported`, `enabled="false"` or a removal marker fails the build.

Run `python3 tests/android/manifest-providers.py` for manifest merge checks.

## Source manifests and build variants

For manifests without a `package` attribute, set `ZIRAN_ANDROID_NAMESPACE`
to the package that owns the component classes. Set `ZIRAN_ANDROID_PACKAGE`
to the installed variant ID. For example, the source namespace can stay
`xyz.waozi.sleep` when the installed package is `xyz.waozi.sleep.moto.debug`.
The build qualifies relative class names before merging receivers and providers.
Run mode reads the launcher from the linked APK. A manifest package that
conflicts with the supplied namespace fails the build.

Set `ZIRAN_ANDROID_MIN_SDK` and `ZIRAN_ANDROID_TARGET_SDK` to the application's
API levels. The minimum must be at least 21. Google Play builds require at
least 23. The namespace and SDK settings do not generate component classes.
Run `python3 -B tests/android/sleep-manifest.py ../../kryon/sleep` to inspect
linked manifest and resource tables without installing an application.

## HEIC photos

The files picker declares `libheif` as an Android package and `jnigraphics` as
an NDK library. Selecting the picker includes the decoder even when an app
uses it only for documents. Apps using only workspace storage omit it. The
shared C photo reader also serves Linux. Android only supplies the file and
bitmap bridge. This keeps HEIC support out of individual apps.

`android/heif.sh` verifies the release archives of
[libheif 1.23.7](https://github.com/strukturag/libheif/releases/tag/v1.23.7) and
[libde265 1.1.3](https://github.com/strukturag/libde265/releases/tag/v1.1.3).
The former reads HEIF containers and applies transformations. The latter
decodes HEVC offline. The NDK builds both into one replaceable shared library
without encoders or runtime plugins. Its `libziran_heif.so` name avoids a
collision with Android 9's system library. The build caches it by ABI, NDK and
recipe, and ships the license texts in `assets/licenses/heif`. To rebuild the
library alone, run `sh android/heif.sh armeabi-v7a "$ANDROID_NDK_HOME"`.

## Kotlin input

Pass a `.kt` entry file to `android/build.sh build`. For a multi-file app,
set `ZIRAN_ANDROID_KOTLIN_SOURCES` to the production source directory containing
that entry. All `.kt` files beneath it compile together, entry first. Keep tests
and other variants outside this directory. `ZIRAN_ANDROID_ROOM_SCHEMAS` can
point to one database's exported version directory for Room metadata.

```sh
ZIRAN_ANDROID_KOTLIN_SOURCES=path/to/src/main \
ZIRAN_ANDROID_ROOM_SCHEMAS=path/to/schemas/com.example.AppDb \
sh android/build.sh build path/to/src/main/java/com/example/MainActivity.kt
```

Paths are relative to the SDK root or absolute. This invokes Ziran's Kotlin
frontend directly. Gradle dependencies and KSP plugins do not run. Unsupported
source constructs stop packaging before native compilation.

## Android application startup

Set `ZIRAN_ANDROID_ZX_APPLICATION` to the fully qualified application class
from the manifest. Android runs the generated class once per process before
creating activities and broadcast receivers. The packaged root module must
export `AndroidApplicationService(name: string): string`. Check the supplied
class name, initialize shared state and return `ready`. Any other response
fails startup. The image stays alive when the last activity closes. Keep
startup short because Android waits for this call to finish.

## Kotlin ComponentActivity classes

Set `ZIRAN_ANDROID_ZX_ACTIVITIES` to a comma-separated list of fully qualified
source classes, for example `org.example.clock.Main,org.example.clock.Ringing`.
For a manifest without a package, set `ZIRAN_ANDROID_NAMESPACE` to the source
namespace. Select concrete `<activity>` entries with explicit `android:exported`
values. Select the target of an `<activity-alias>` only. Android keeps control
of permissions, intent filters, launch modes and alias resolution.

Each selected class extends `com.ziran.app.ZxActivity` and inherits its launch
path. A Kotlin entry containing activities and no `main` function supplies a
window, handles Back events and disposes the screen on destruction. A custom
TSX window can call this function and bind the returned `view` and
`onDocumentKeyDown` callbacks.

```ts
function AndroidCurrentActivityService(frame: () => void, saved: unknown[] | null = null): any
```

The generator requires a window and checks the root export signature. For an
import used inside a custom window, it checks the symbol because imported
exports lack type descriptors. Packaging does not prove Kotlin class dispatch,
new intent delivery or saved state restoration.
Run `sh tests/android/zx-activities.sh`
to check generation with the existing compiler. Run
`python3 -B src/compiler/frontends/kotlin/tests/sdk/kotlin_compose/check.py` to exercise the generated
window through three native lifecycle cycles with a test intent. The probe
also renders between destruction and recreation to catch stale owners.

## ZX job services

Set `ZIRAN_ANDROID_ZX_JOBS` to comma-separated fully qualified `JobService`
classes. Each needs a manifest service with an explicit `android:exported` and
`android:permission="android.permission.BIND_JOB_SERVICE"`. The generated class
keeps the manifest name. It calls the `AndroidStartedService` export of started
services with `create`, `startJob`, `stopJob` and `destroy`.
`startJob` and `stopJob` carry `job` with a `token` and `jobId` and return `true`
or `false`. The `background-jobs` service schedules and cancels jobs. The
`started-services` request `jobFinished` ends one by its token.

`bash tests/android/zx-jobs.sh` checks generation and Java compilation. Add
`--device` to run finished, stopped, declined, cancelled and cold-process jobs
through JobScheduler on the attached Moto.

## Private ZX broadcast receivers

Set `ZIRAN_ANDROID_ZX_RECEIVERS` to comma-separated fully qualified classes
such as `org.example.clock.AlarmReceiver,org.example.clock.Bedtime`. Each
must be declared with `android:exported="false"` in the manifest. The build
generates those classes in the source namespace and requires two exports on
the packaged image's root module.

- `AndroidBroadcastService(request: string): string` receives a JSON object
  with `component` (`packageName` and `className`), `flags`, `extras` and
  any supplied `action`, `packageName` and `data` URI. Each extra has `type`
  and `value`. The types `int`, `long` and `uri` carry strings. `boolean`
  and `string` use their JSON values. `intArray` and `intList` hold numbers.
  Any other value arrives as `parcel`: base64 with its `className`, or a null
  `value` if Android cannot marshal it. Host services can decode it.
- Return `done` when finished or `pending` to keep the Android result open.
  `AndroidBroadcastServiceFrame(): boolean` advances pending work for all
  receivers and returns whether more work remains. Each frame advances
  ready asynchronous jobs, including delays scheduled
  through `ziran/process/schedule`. The next delay can wake the service
  before its regular 250 ms poll. The runtime finishes the
  corresponding Android results when the frame returns false. Android result
  ownership expires after 8.5 seconds. Use a service for longer work.

For independent completion, return `pending:` followed by a unique token of
1 to 16 decimal digits. Export `AndroidBroadcastResultService(request: string): string`
to return `done` or `pending` for `poll:<token>` and release the token on
`expire:<token>`. A completed delivery is acknowledged immediately, even
when another receiver still has work in the same process.

An `AppWidgetProvider` is one of these receivers. Keep its
`android.appwidget.provider` metadata in the manifest. The `app-widgets` service
finds its widget IDs and updates their text and click intents.
`bash tests/android/zx-widgets.sh --device` binds, updates, clicks, resizes and
deletes one on the attached Moto.

`sh tests/android/zx-receivers.sh` checks the root exports, manifest scope
and Java compilation. The Kotlin context device probe checks message types.

Run `bash tests/android/receiver-device/check.sh` with the attached Moto to
build and sign a test APK and its separate instrumentation driver. The app
contains no activity. An exact alarm wakes its receiver process, then ordered
broadcasts test delayed work, cancellation, concurrent delivery and recovery
after the result deadline. The script checks the embedded image bytes and
per-run log markers before removing both test packages.
