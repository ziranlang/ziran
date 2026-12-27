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
