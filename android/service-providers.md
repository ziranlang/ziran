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
