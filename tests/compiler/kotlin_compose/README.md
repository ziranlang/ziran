# Kotlin Compose compiler reference

From the SDK root with Sleep's smooth dependencies available locally, run

```sh
paths=$(mktemp "$TMPDIR/sleep-compose.XXXXXX")
trap 'unlink "$paths"' EXIT
(cd ../../kryon/sleep && ./gradlew --offline --max-workers=1 \
  -I ../../ziran/ziran/tests/compiler/kotlin_compose/classpath.gradle \
  -PcomposePaths="$paths" sleepComposeClasspath)
python3 -B tests/compiler/kotlin_compose/reference.py "$paths"
python3 -B tests/compiler/kotlin_compose/activity_reference.py "$paths"
python3 -B tests/compiler/kotlin_compose/uri_reference.py "$paths"
python3 -B tests/compiler/kotlin_compose/heart_reference.py "$paths"
python3 -B tests/compiler/kotlin_compose/flow_lifecycle_reference.py "$paths"
```

`ActivityContracts.kt` and `Permissions.kt` check six AndroidX contracts, including
how the alarm picker passes a default or saved tone and reads the selected URI.
`UriAccess.kt` checks persisted grants, document trees, backup stream modes and the
restore picker's initial folder. The same command runs `DiaryStreams.kt` on the
JVM with Unicode text, blank rows, mixed line endings and an invalid header.
`HeartLaunch.kt` checks the Bluetooth enable callback and permission rechecks
in JVM bytecode. Opening the picker, retaining access and connecting a heart
monitor still require device tests.

`FlowLifecycle.kt` checks how AndroidX collects state and database flows while a
screen is active. `AudioLifecycle.kt` checks both audio status subscriptions,
the two keys used to recheck permissions and the stop callback for a clip.

`State.kt` exercises a nested composable call, keyed and unkeyed `remember`,
delegated integer state, explicit state access and mutation inside a callback.
The check inspects the generated JVM methods for composer parameters, slot
operations and reads and writes of both state types. `Invalid.kt` must produce
four Compose errors at three call sites. Passing by rejecting the annotation
itself would miss the distinction between a render and an event callback.

Run `python3 -B tests/compiler/kotlin_compose/check.py` with the built SDK.
Run `python3 -B tests/compiler/kotlin_compose/brushes.py` to compare gradients, borders, bundled
images and padded sizes with Compose geometry in a window on a private display.
The ZX host imports the same Kotlin source and passes its rendering scope to
`screen`. It checks updates after clicks, changes the key while the handler
is disabled, verifies independent state retention, then disposes the root.
The check rejects each invalid call in both source orders, an unrelated
annotation and a call to a later composable declared via an import alias.
Android widget layout and frame scheduling still require device checks. The whole app gate is `tests/compiler/kotlin_sleep_app.py`.

`Rows.kt` covers the alarm list's callback boundaries. Kotlin accepts a
composable inside `item` and `items` content. `InvalidRows.kt` checks that
both `key` and `contentType` reject `remember`. The ZX host invokes `scaffoldRows` with a measured window, checks the bar and
snackbar and moves the mounted range across a header and keyed items. It
checks each invalid selector separately. The reference uses Foundation and
Material 3 from Sleep and inspects the JVM calls to both libraries.

`Content.kt` passes composable functions with zero and one argument through
nested wrappers. The JVM check inspects both function signatures. The ZX
check omits a default argument and changes a captured value while retaining
the first `remember` result. A separate negative check invokes composable
content from an ordinary event handler.

`Saved.kt` checks three `rememberSaveable` calls. Only the query takes `id`
as an input. The JVM check verifies the input arrays and delegated reads and
writes for the integer page, string query and nullable long editing value.

`Columns.kt` passes composable `ColumnScope` content through `cardBox`.
Kotlin inlines both columns. The check looks for the outer measure policy
and receiver invocation, then the remembered slot and two `tick` calls with
the inner measure policy between them. These bytecode checks do not exercise
process restoration or measure a rendered layout.

`Dialog.kt` imports Material 3 `AlertDialog` under an alias. Its title, body
and two action slots each use `remember`. The ZX test checks composition order
and dispatches a cancel event after rendering. Negative cases reject missing
or duplicate arguments and composable calls in the dismissal callback.

`Box.kt` exercises `BoxScope`, indexed chart entries, repeated weekdays and
multi-key groups that move with a changing list. `Flow.kt` passes a
`FlowRowScope` through a wrapper and uses the spacing and distribution of
Sleep's alarm and monitor controls. Native layout tests live in `modules/ui/tests`.

`Buttons.kt` distinguishes rendering from clicks for four Material variants,
including disabled actions, custom sRGB colors and an explicit corner radius.
`Field.kt` uses conditional password masking and a composable trailing action
in the same form as Sleep's automation destination. The JVM reference checks
the generated Material calls against the libraries used by Sleep.

`TextStyles.kt` puts the same Material 3 text arguments in opposite orders.
The JVM check follows argument evaluation and reloads through the compiler's
local slots and verifies the mask of omitted defaults. `Dimensions.kt` uses
a callback to supply a square's edge, along with the spacing and weights of
Sleep's settings rows. `Destinations.kt` exercises bottom navigation labels,
selection, a disabled filter chip and a fully qualified Material text button.
The reference compiles both layouts against Sleep's Compose libraries.

`Settings.kt` pairs a labeled switch with the stepped Sleep goal and sound
threshold sliders, a continuous mix slider and a polite live region. It uses
the same Material 3 value and change callback signatures as the app.

`TrendLayout.kt` covers weighted chart bars with conditional spacing, fractional
height, rounded ends, color opacity, gradient stops and accessibility labels.
`Plot.kt` uses a measured canvas and relative coordinates. `Icons.kt` exercises
all 26 rounded icons used by Sleep with the AndroidX libraries on the reference
classpath. It also passes an ImageVector through a typed composable parameter.
`Toolbar.kt` launches a suspended job from a button so the host can check how
redraw, removal and disposal affect its lifetime.

`Effects.kt` checks registration, key changes and cleanup for `DisposableEffect`
and `LifecycleResumeEffect`. The JVM check inspects calls against AndroidX.
`window-host.c` binds the native window and scroll providers for headless ZX
checks. Building this host requires GTK 3 and libcurl development headers,
`pkg-config`, `build/libzx.a`, `build/zx-view.so` and `build/zx-html.so`.
