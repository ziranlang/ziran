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
