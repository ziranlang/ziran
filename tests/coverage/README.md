# Standards coverage

Format behavior is separate from related API compatibility on the coverage
overview. See [the format workflow](standards/README.md) for independent
CommonMark/GFM, RFC 4180 CSV, IANA TSV, Gnumeric XML, ODS and XLSX fixtures.
The spreadsheet profiles measure import and export separately. ODS and XLSX
also exercise the portable workbook reader on original and modified packages.
Marked keeps its pinned upstream API oracle.

## Networking and text measurements

Run `python3 tests/coverage/standards/network_text.py` on Linux with `uv`,
the SDK dependencies and user network namespaces enabled. This runs the
pinned Unicode vectors, international host checks, Linux socket peers,
local web servers and six ZX frontends. A failed run leaves the last
successful `website/site/assets/network-text.json` in place.

Run `python3 website/scripts/site_network_text.py` to publish that evidence into
the local catalog and six reports. Review and commit the measurement
and generated pages together. `python3 website/scripts/site_deploy.py --check`
checks that each report references the same measurement and each catalog
card matches its total. Deployment is separate from pushing to Git.

## Networking

Run `node tests/coverage/run.ts ip`, `node tests/coverage/run.ts tcpip` and
`node tests/coverage/run.ts requests` individually. The IP suite compares
literal and CIDR operations to Python ipaddress on six frontends and three
execution paths. The transport suite drives the real lwIP packet interface
from ZX, validates checksums independently and uses simulated elapsed time
to check SYN retransmission without external traffic. It covers selected
wire and stream behaviors. It does not test a physical link, congestion
under load, all RFC requirements or browser socket access.

`python3 tests/coverage/network_inventories.py ip` and the same command with
`tcpip` pin the RFC texts and list the selected rules. Inspect the changed
hashes and section links before accepting a refresh. The Requests inventory
and reference interpreter are described in [pylibs](pylibs/README.md).

## Document readers

`npm run coverage:documents` runs plain text (UTF-8), PDF, DOCX, PPTX, ODT,
ODP, CommonMark, GFM, CSV, TSV, ODS and XLSX serially. Run one with its own
command, for example `npm run coverage:pdf`. Use `-- --inventory-only` for
an offline inventory with no observations. `-- --require-complete` fails when
any pinned entry fails or lacks a passing observation. An inventory can pass
while visual layout, platform parity and broader prose requirements remain open.

To update one reader, select the same suite in both commands. The publisher
checks its observations and source hashes and leaves unrelated pages untouched.
Omit `--suite` for a complete `coverage:documents` report.

```sh
npm run coverage:pdf -- --require-complete --output "$TMPDIR/pdf.json"
python3 -B website/scripts/site_reports.py documents --suite pdf --report "$TMPDIR/pdf.json"
```

The TXT suite compares the ZX codec with Python strict UTF-8. It checks both
ends of each RFC 3629 section 4 alternative, every continuation byte, mixed
text, BOM preservation and malformed sequences. The PDF suite distinguishes
reader behavior from authoring, tracks the Arlington model and lists content
operators. Office inventories include shared schema declarations. A package
opening successfully gives no automatic credit to those declarations.

## Other suites

These suites measure progress toward current HTML, CSS, JavaScript and TypeScript support,
the Lua and C versions Ziran's frontends compile, and selected library APIs.
Run them explicitly; `npm run check`, the default build and CI do not invoke them.

JSON and XML have independent [data format grammar inventories](standards/README.md).
They retain unsupported productions in the total. JSON comparisons exercise all
six supported language frontends; XML compares those callers on the native DOM host.

The [Python-compatible library suites](pylibs/README.md) cover re, pathlib,
collections, datetime, struct, random, Requests, NumPy, itertools, argparse and
Tkinter. Their comparisons exercise C, Java, TypeScript, JavaScript, Lua and
Python callers against independently pinned Python reference implementations.
Public names without a behavior comparison remain Untested.

For computed CSS, rendered pixels, event dispatch, accessibility, application workflows,
platform parity, diagnostics and additional JavaScript profiles, see
[behavior checks](behavior/README.md). Those results are scored separately.

For upstream samples, boundary cases and generated comparisons, see the separate
[conformance runner](conformance/README.md). Its standalone results do not alter inventory counts. The JavaScript inventory suite shares its reference engines and adds Test262 helpers, modules, async and negative cases.

```sh
npm run coverage:html
npm run coverage:css
npm run coverage:json
npm run coverage:xml
npm run coverage:typescript
npm run coverage:javascript
npm run coverage:lua
npm run coverage:c
npm run coverage:java
npm run coverage:python
npm run coverage:react
npm run coverage:three
npm run coverage:libgdx
npm run coverage:raylib
npm run coverage:raygui
npm run coverage:direct2d
npm run coverage:marked -- --require-complete
npm run coverage:xterm -- --require-complete
npm run coverage:mui
npm run coverage:cui
npm run coverage:ui
npm run coverage:compatibility
npm run coverage:react-native
npm run coverage:react-dom
npm run coverage:android
npm run coverage:android-ndk
npm run coverage:linux
npm run coverage:windows
npm run coverage -- --output ~/.local/share/ziran/coverage/current.json
npm run coverage:publish
```

The runner needs Node 22.18+, Python 3 for reference refreshes, Make and a C11
compiler, `CC` or else `cc`. Native checks compile LLVM IR with `clang -O2`, one unit for each
module as `ziran build` does. A suite keeps the objects of units that several programs share. Lua batches also need
GNU `objcopy` to isolate each image and Emscripten (`emcc` or `EMCC`) for
the browser runtime. JavaScript and TypeScript need Emscripten too: a program
runs on the engine that its web build picks, which is the C engine for programs
that wait. `npm ci`
installs the pinned reference TypeScript checker. Tests run
sequentially and delete their temporary sources and executables. Reports default
to stdout; `--json` produces the full matrix. `--output` writes a report outside
the checkout. `--require-complete` exits unsuccessfully while any inventory
feature is failing or untested.

A run ends with an error, and publishes nothing, when a suite program gives no
result at all, for example because it does not build. It also ends with an error on
a failure or a lower number of passes that `expected.json` does not list. That file
holds the passes per suite and backend from the last published runs, and the known
failures as `"case"` or `"case backend"`. Update it when a published run adds cases.

`npm run coverage:ui` runs all 15 measured suites in [UI category order](ui.json)
sequentially and requires every inventory feature to have passing cases. The site
scores the sixteenth card, React DOM, from React entry points. Use `-- --output
/absolute/path/ui.json` for one report outside the checkout. React and MUI cases
compare component behavior against the pinned libraries. Run the native visual
examples separately to check layout, platform styling and input on a phone.

## Python

`npm run coverage:python` uses CPython 3.13, Tk 8.6, Xvfb, xauth, NumPy,
Requests, Pillow and PyYAML. Regenerate the [inventory](python/inventory.json)
with `python3 -I -S tests/coverage/python/refresh.py` under CPython 3.13.5.
It includes the abstract grammar, public builtins and their members including standard site helpers,
`sys.stdlib_module_names`, the exports and class members of the pinned module
list in `python/refresh.py`, Tkinter and ttk `__all__` exports and four package
examples. Each name list is hashed in sorted order with one line per name.
The runner validates declared targets against the AST and compares exact
stdout with CPython. Tk programs use the Linux host in separate private Xvfb
sessions. Programs with observed calls to both spawn a child and wait for it
run on Linux ZX and native executables. Their results declare `linux-process`
and omit the browser backend. Portable watcher operations run separately.
Other programs also run in Chromium or the portable interpreter.
A passing module row only covers the operations in its examples. Untested
names remain in the denominator. See the [frontend guide](../../docs/python.md).

```sh
npm run coverage:python -- --output /tmp/python-report.json
python3 website/scripts/site_reports.py update --report /tmp/python-report.json
```

## Java

`npm run coverage:java` compares Java source programs with JDK 21. Each case
targets one exported JDK declaration or one leaf section in chapters 3–18 of the
[Java SE 21 Language Specification](https://docs.oracle.com/javase/specs/jls/se21/html/index.html).
Chapters 1, 2 and 19 cover introductory material, grammar notation and the
collected grammar. Run `python3 tests/coverage/java/refresh.py` to regenerate the
inventory from the pinned table of contents and OpenJDK 21.0.13.1+2-1-deb13u1-Debian.
`PublicApi.java` lists unqualified exported packages, their visible types and
public or protected fields, constructors and methods. It hashes sorted signatures
and counts overloads separately without initializing the classes. The suite uses the saved inventory
offline.

The runner freezes the compiler, interpreters, native headers and runtime inputs
before comparing programs and records their hashes in the report.
The JDK runs each program in a fresh JVM. A program can batch up to 128
checks, each with its own output line and result. `ZIRAN_COVERAGE_JOBS`
sets the number of parallel comparisons and defaults to one. The report
preserves [fixture order](java/README.md) across workers. A reference failure
stops the measurement. Ziran compiles the same files to ZX. A case passes
when the ZX interpreter, portable JavaScript interpreter and native executable
all exit successfully with the same output as the JDK. A rejected program or
output mismatch counts as a failure. The score counts each JLS section and
JDK declaration once, including untested entries in the denominator. The
[libGDX API](#libgdx) has its own inventory and score.

```sh
npm run coverage:java -- --output /tmp/java-report.json
python3 website/scripts/site_reports.py update --report /tmp/java-report.json
```

## raylib and raygui

`npm run coverage:raylib` compares C99 programs with the pinned raylib 6.2
Linux x86-64 release. It needs a C compiler and the X11 development library for
linking the upstream archive. The reference runs in a private `tools/private-display`. Set
`RAYLIB_ARCHIVE` to a local copy of the release tarball to run offline. The
runner verifies the archive and header digests and checks all 619 public
function declarations plus public types, fields and constants against the saved inventory. Each offscreen case must
agree on ZX, portable JavaScript, packaged Chromium and the emitted native
executable. The runner compares application images byte for byte before browser
execution.
The separate `audio.c` program compares device, sound, stream and music behavior
on ZX with the native Audio provider, the emitted native executable with that
provider linked in, and a packaged web application in private Chromium. It needs
the Audio provider's native development packages and Chromium. The browser gets
a trusted keyboard event before starting, with the normal autoplay policy and
the real AudioContext. These checks compare API observations. They do not record
physical speaker output. The runner captures hashes of the provider, browser
application, Wasm module and worker alongside the compiler and source inputs.

For `AttachAudioMixedProcessor` and `DetachAudioMixedProcessor`, pan two sounds
entirely to opposite channels and mute the master. Inspect a block containing
both voices. In the last stereo frame, add an offset, halve both samples and
add the same offset again.
Compare both channels with upstream, then detach the offset once and verify
that both registrations disappeared. Removing the halving callback must restore
the original pair. This tests the final mix before master volume.

`window.c` runs on a private 1280 × 1024 X11 display and a packaged Chromium
canvas at the same screen size and scale. The Linux ZX and native builds need
SDL2, X11 and XRandR development files. The reference reads title, size hints,
opacity and presented pixels directly from X11. Compare these with the host
window or canvas after changing state, including a manual buffer swap. Monitor
selection covers centering on a single display. Match the Xvfb name against a
named virtual Chromium display with Window Management permission and check
both out-of-range indices. Check icon replacement and
ordered dimensions through X11 properties and favicon links. Input cases use
`xdotool` and `xwininfo` on private X11. The reference needs XFixes and
Xcursor development files and the Adwaita cursor theme. Compare four X11 cursor
bitmaps and hotspots with the 24-pixel theme images. Check SDL's active cursor
and the browser's computed CSS. Chromium dispatches synthetic DOM key
and pointer events during real focus changes. Compare exit key remapping,
focus recovery, cursor visibility, pointer crossings and recentering. These
checks do not establish that asynchronous pointer lock was granted.
For file drops, `drop.c` sends a URI list over Xdnd to the private X11 window.
Chromium dispatches a synthetic drop with two `File` objects. Compare ordered
basenames, including a space and a non-ASCII character, list identity, all
three frees and the empty state after unload. Browsers expose no local paths.
For `SetGamepadMappings`, the reference feeds axis, button and hat values to
the pinned GLFW library. All three Ziran targets feed the same sample into the
C99 controller mapper. Compare replacement and filtering, button transitions,
inversion, half axes and invalid bindings. This exercises mapping logic without
requiring a physical controller or measuring vibration.

For a separate SDL vibration check, run `node tests/coverage/raylib/vibration.ts`
on Linux with SDL 2.24 or later and no attached controllers. The script verifies
`rcore_desktop_sdl.c` from raylib 6.2 and compiles its vibration function in
isolation. Set `RAYLIB_SDL_SOURCE` to that source file to run offline. Compare
SDL virtual joystick callbacks against ZX and native output, including motor
order, clamping, ignored requests and stop events. This cannot establish
physical vibration or a browser actuator result. The pinned Linux binary uses
GLFW, so this check stays outside the compatibility score.

For `GetClipboardImage`, seed the clipboard with a two-pixel PNG. Read twice,
release the first copy and inspect both RGBA samples, including partial alpha.
Replace the clipboard with external UTF-8 text while the application waits for
B. Require a frame to wait at least 150 ms and observe the press. After
`DisableEventWaiting`, run eight frames without more input and check that B is
held but no longer newly pressed. Chromium uses a Playwright keyboard event.
Check `GetClipboardText` both before and after replacing the external text.

For `SetClipboardText`, `xclip` reads the private X11 clipboard while the
application still owns the selection. Chromium uses a separate context with
clipboard read and write permissions. Compare the bytes read back, including
non-ASCII characters and a newline. A submitted write alone cannot pass.
For `OpenURL`, the driver types a temporary loopback port before Escape.
The reference and Linux programs use `xdg-open` with a private headless Chromium
profile and an isolated D-Bus session. The browser program opens a new page
without an opener. Compare the path and encoded query received by the local
HTTP server and check the loaded page title. No external site is contacted.
Window cases report `browser` alongside ZX and native. The runner records hashes
of the window provider, image and packaged web files.

Run `python3 tests/coverage/raylib/x11.py` from the SDK root for additional
Linux checks outside the cross-platform score. The script uses the
same verified release, `xclip` and `xdotool` on private Xvfb displays. It
checks the X11 window ID across resize and presentation, two independently
owned clipboard images including alpha, and external and replaced UTF-8 text.
A delayed key press wakes a waiting frame. After disabling event waiting,
eight more frames must finish without additional input. The reference, ZX
and native programs must all pass. The two Ziran runs use the same ZX image.
They also check that the borrowed ID is cleared on close and Xvfb supplies
neither a physical output size nor a mode clock.

Run `node tests/coverage/raylib/suspension.ts` to check nested synchronous
calls to a separate Blob reader in the interpreter and compiled web runtime.
Check cancellation, rejection, cleanup, ordinary promise identity and call counts.
Run `node --experimental-transform-types tests/coverage/raylib/suspension-wasm.ts`
with `build/ziran-compile` and Emscripten installed. This runs a C program on
the WebAssembly executor and checks that a Blob read resumes exactly once on
success, rejection and cancellation. A second read and a synchronous size query
must still complete in order.
Run `python3 tests/coverage/raylib/supplement.py` for the unscored rendering,
trace callback and browser permission checks. This needs the same release and
browser dependencies as the main suite and no connected gamepad.

`managed.c` and `borderless.c` use `xfwm4`, `xprop` and `dbus-run-session` on
private 480 × 320 Xvfb displays. Check mapping and flags after minimization,
maximization and restoration. A maximized client must fill the width and more
than three quarters of the height, allowing for window decorations. Restoration
must return to 192 × 124. The borderless program also checks the original
Linux client position on exit. Each Chromium document gets a fresh keyboard
activation. After the synchronous C entry yields, the driver checks the real
fullscreen element and drawing buffer, then exits and checks the restored size.
Borderless mode must cover the screen at its original resolution. The browser
checks establish canvas behavior, without changing hardware display modes.

For `SetTargetFPS`, measure three consecutive frames at 25 fps. Start the
clock before the preceding `EndDrawing` records its frame boundary and polls
input. Require at least 119 ms overall and at least 39 ms per reported frame.
Measure `WaitTime` separately.

The offscreen program renders into CPU images. Drawing comparisons require nonempty output,
bounds and centroid within one pixel, coverage within 10% or two pixels and
mean RGB components within five levels. Rotation checks dimensions and channel
totals with up to one level per 16 pixels for floating-point rounding. Other
image checks compare dimensions, format and a checksum of the full buffer.
These cases use a hidden window, automation events and supplied font atlases.
Cleanup cases observe the exact addresses released, including nested owned
buffers. The upstream executable wraps `free` through the linker; ZX and portable
execution use a forwarding header observer. Both still perform the real frees,
and unrelated releases do not count. Texture and framebuffer cleanup compares
the resource registries before and after release, including attachments.
A call without a measured result earns no credit.

The 619 declarations include functions without equivalent observations on all
runners. The X11 window handle and vibration checks above remain unscored,
as do the following APIs.

- `GetMonitorPhysicalWidth`, `GetMonitorPhysicalHeight` and `GetMonitorRefreshRate`
  have no matching browser metadata. Verify zero values and a null native
  handle separately in Chromium. The X11 provider reads output data directly.
  Xvfb's estimated monitor rectangle cannot establish physical measurements.
- `UnloadVrStereoConfig` only logs that it is unimplemented in raylib 6.2.
  Check the filtered and delivered callback without claiming resource release.
- `ImageDrawTextPro` has an empty body in that release. Compare the Ziran
  extension against independently positioned upstream `ImageTextEx` and
  `ImageDrawImageEx` results for straight, rotated and clipped text.

To regenerate the inventory after updating the pinned release, use
`python3 tests/coverage/raylib/reference.py /tmp/raylib-reference --refresh`.

The public `ziran/raylib` package contains separate `raylib.c` and `raygui.c`
entries. `npm run coverage:raygui` uses the same comparison runner with the pinned
raygui 5.0 header. In addition to the 61 functions, [typed probes](raygui/members.h)
exercise 423 public types, fields, enum values and macros. They compare control
events, style writes and readback, font and image data, and the formatted label
and pixel digest of each named icon. These are source-level checks. They do not
establish binary layout compatibility. The runner packages the same
ZX image for private Chromium and checks byte identity before execution. Each
control, style and rendering observation must match the reference on ZX, portable
JavaScript, packaged Chromium and native execution. The report records the image,
web files and browser worker hashes. Set `RAYGUI_HEADER` for an offline run.
Use `--suite raygui --refresh` on the reference command to refresh
the raygui inventory after reviewing a version change.

## Direct2D and DirectWrite

`npm run coverage:direct2d` compares one C99 program with Direct2D 1.0 and
DirectWrite 1.0 on Windows. The [inventory](direct2d/inventory.json) counts
the methods declared directly by each C interface, functions, types, fields and constants
in MinGW-w64 14.0.0 `d2d1.h` and `dwrite.h`. Inherited methods count once,
under their declaring interface. The same `cases.c` program built against the
system libraries on Windows wrote
[reference.txt](direct2d/reference.txt), whose SHA-256 the inventory pins, so
measurement needs no Windows host. Each case must produce the same observation
on ZX, portable JavaScript and the emitted native executable, using the
`ziran/direct2d` module. The cases round geometry areas and lengths to whole
units and other floating-point values to thousandths. WIC bitmap comparisons
use [shared tolerances](graphics.ts), with bounds and centroid within one pixel,
coverage within 10% or two pixels, mean RGB within five levels. Text layout,
fonts and windows are not measured.

To record new observations on Windows, use GCC with the pinned MinGW-w64
14.0.0 headers. Older headers can omit geometry tolerance arguments. Run
`python tests/coverage/direct2d/reference.py --record`. To regenerate the
inventory from the two pinned headers without changing the recording, run
`python3 tests/coverage/direct2d/reference.py --refresh /path/to/mingw/include`.

## libGDX

`npm run coverage:libgdx` inventories public declarations in the
[libGDX 1.14.2 core JAR](https://github.com/libgdx/libgdx/releases/tag/1.14.2).
The first run downloads that file from Maven Central and verifies its SHA-256.
The reference process uses `java` and `javac` from a JDK with source-file
launch support. Each probe runs the same expression in an upstream Java process
and in Java and TypeScript clients compiled to ZX. Numeric comparisons allow
`1e-6` relative or absolute error. Use `-- --output /tmp/gdx.json` for package counts, erased
signatures, individual results and all untested declarations. The separate
`replay` section compares [Petal Catch](../../examples/gdx/Catch.java) with
upstream at ten-tick intervals. A difference in any state field fails the
run without changing the per-signature counts.

The main `npm run coverage` report includes the same libGDX comparison. To
refresh just that section of the coverage site, capture the inputs and run the
suite in the shared report format. The site verifies that the inputs are still
current before it records the measurement.

```sh
python3 scripts/site_coverage.py capture libgdx --output /tmp/gdx-inputs.json
node tests/coverage/run.ts libgdx --output /tmp/gdx-report.json
python3 website/scripts/site_reports.py update --inputs /tmp/gdx-inputs.json --report /tmp/gdx-report.json
```

Count declared public members once, with distinct overloads. Exclude synthetic
and bridge members. Types and fields get their own rows and calling a method
does not mark the entire class as passing. A disagreement fails the run.
`-- --require-complete` also fails on any untested row. Rendering, platform
support, Java language conformance and extensions such as Box2D and Bullet
need independent measurements.

## Module performance

Run `npm run bench:modules` for the [xterm and Marked benchmarks](../benchmarks/modules/README.md).
They time edits and bulk input on the ZX interpreter, as native executables and in
the pinned upstream libraries, check that every output matches, and report latency,
throughput, peak memory and reuse. Timing results are independent of the
compatibility totals.

## Marked

`npm run coverage:marked` measures the portable C implementation in
`modules/marked` against the pinned Marked package. The inventory derives
from runtime exports, the published class declarations, function properties and
default option keys. Cases cover block and inline parsing, token streams, grammar
rules, renderers, extensions and hooks. The [CommonMark 0.31.2 examples](https://spec.commonmark.org/0.31.2/)
provide additional inputs. Expected results come from Marked, including where
it differs from CommonMark. The C, TypeScript and Lua probes must agree with
those results in the ZX interpreter and as native executables. Refresh with
`node tests/coverage/marked/inventory.ts`.

## xterm.js

`npm run coverage:xterm` compares the `modules/terminal/xterm` entry with the
pinned `@xterm/headless` and `@xterm/xterm` packages. The two type declarations
supply the public API inventory. The reference input handler supplies the VT
sequences. The browser cases need Chromium on PATH or the `CHROMIUM` path.
C, TypeScript and Lua drive the same terminal engine through ZX. Each case
compares a concrete observation such as cell content, cursor position, an event
or an option value. An option round trip covers the property itself. Visual
rendering, operating system integration and third-party add-ons have separate
behavior beyond those observations. Refresh with `node tests/coverage/xterm/inventory.ts`.

## Three.js

`npm run coverage:three` compares operations on the C-backed constructors in
`modules/three` against the pinned Three.js r180 reference. Both the ZX
interpreter and compiled native executable must agree with the reference.
For graphics, the upstream package runs offline in headless Chromium. Put
`chromium` on `PATH` or set `CHROMIUM` to its executable. All Ziran observations
come from the shared C module. C, Lua and JavaScript clients also import the
compiled `three.zx` to submit the same indexed triangle as the typed client.
The denominator includes named exports, constants, static and prototype members, and public fields assigned by constructors. Each pass
covers the specific observations in that case. The suite does not measure
pixel fidelity, full class behavior or add-ons. Refresh the inventory with
`node --experimental-transform-types tests/coverage/three/inventory.ts`.

## JavaScript / Test262

`npm run coverage:javascript` selects 256 eligible files deterministically with
seed 262. Use `-- --limit 16 --seed 262` for a short measurement, or raise the
limit explicitly for a broader run. Use `-- --only test/built-ins/RegExp/escape/cross-realm.js`
to rerun an eligible file outside the sample. Separate multiple IDs with commas.
Set `ZIRAN_COVERAGE_JOBS` to run cases in
parallel (default 1). Workers share frozen compiler and runtime artifacts and
use separate directories for generated programs. The HTML provider stays beside
the frozen runner for scripts that access the document. For images importing
`html.document`, including through script-level `this`, link the same provider
on native and run the portable interpreter in a private Chromium page.

Set `ZIRAN_COVERAGE_CASES` to a folder in memory such as `/dev/shm` to keep the files of
the running cases, about 20 MB for each job, off the drive.

For long runs, set `ZIRAN_TEST262_LOG` to a new file outside the checkout.
The first JSON line records the seed, selection size and frozen input and artifact
hashes. Each following line records a Test262 result and its zero-based index in
the selection, in completion order. After an interruption use complete lines to
identify cases for `--only`. This diagnostic log never supplies coverage credit.

Each selected runtime file uses the pinned harness for its
assertions. The original strict SameValue subset retains its direct SameValue
check on Ziran. Other tests load the helpers listed in the metadata and count
successful boolean, SameValue, notSameValue, throws and compareArray checks.
Scripts use a function body with the requested strictness. This wrapper does
not reproduce full global Script semantics. Modules keep their relative imports
in isolated directories. Async files must complete with one successful `$DONE`.

The [shared adapter](conformance/README.md) compares completed counts on ZX,
native and portable web. V8 runs first. Synchronous scripts also support the
pinned JavaScriptCore and engine262 references. Async scripts require V8 or
JavaScriptCore. Only V8 loads the pinned module graphs. A reference that
completes without an assertion requires a matching zero from all three targets.
A missing reference leaves the file untested. Runtime failures and rejected
positive cases fail when a reference result is available.

Parse negatives run unwrapped. They require a SyntaxError from the pinned
Node parser and a matching class of early diagnostic at a location in the
input file from the Ziran compiler. An unrelated error, crash, missing file or
timeout cannot pass. These cases have no runtime observations.

The limit also bounds the separate API programs. To select just one, use
`-- --only api/array-map`. The pinned reference checker emits JavaScript from
shared behavior fixtures. Node or Chromium supplies the expected output.
Only those emitted JavaScript modules run through Ziran for this suite.
The TypeScript suite's results and type checks supply no JavaScript credit.

The Python, JavaScript, TypeScript and Lua suites run their web programs on one engine
with every part. `ZIRAN_COVERAGE_CUT=1` gives each program the engine of its own web
build instead, with only the parts that it needs. That takes a little longer and shows
parts that a build leaves out by mistake.

The denominator includes **all 54,293 pinned Test262 files** and **13,313
ECMAScript and DOM entries**. The adapter can select 53,999 files. Six
positive synchronous raw files run as written, without a prelude or wrapper. They must
exit successfully without output and count zero assertions. Three runtime
negatives run the exact first-line comment source as a separate script using
`vm.Script` in V8 and indirect `eval` in Ziran. The observer verifies a genuine
`EvalError` and compares its message. Each case counts one exception check.
Standalone `noStrict` programs use a literal `Function` body. Programs with
module dependencies keep their module context.

For tests that load `testTypedArray.js` or declare immutable buffers, the
pinned V8 reference enables `--js-immutable-arraybuffer`. This lets the
upstream helper exercise the same immutable argument factory as Ziran.

Seven blocking
`Atomics.wait` files use isolated processes and the pinned Node reference.
Three asynchronous `Atomics.waitAsync` files use the upstream Atomics helper,
real timers and a monotonic clock. The single-agent host handles direct timer and
clock calls. Tests that start agents use a separate host and require real
concurrent execution.

For 33 negative module resolution tests, the reference parses the entry,
loads its dependencies in source order and links without evaluating the graph.
The compiler must reject the corresponding missing export, malformed dependency
or invalid JSON. Neither these checks nor early syntax errors count as runtime
assertions. Eight negative module evaluation tests must link first, then
throw the expected exception during evaluation. A missing dependency, a
link error or a different exception fails the check.

Fifteen synchronous scripts request garbage collection. The reference runs
with V8's collector enabled. The same C99 binding invokes the ZX collector
on ZX, WebAssembly and native targets. Each script must reach a collection,
even when it contains no assertions. The 294 excluded files are helper modules.
Their importers can exercise them, but each helper remains searchable and
untested as a standalone file.

For runtime JSON, text and byte imports the adapter selects engine262 from the
source features before execution. It keeps resource bytes separate from executable
source and checks module identity by resolved path and import attributes.
ECMA-262 edition 16 supplies intrinsic globals and standard call spellings alongside the pinned ESNext and DOM declarations. File assertions never cover a global API implicitly. JavaScript and TypeScript
share `library/` IDs, including `library/console` and its 20 declared methods.
Each language requires its own runtime evidence for those IDs. A type-only
success is visible in the evidence and leaves an API Untested. A failed case
marks its row Failing. A row with unresolved cases and no failures stays Untested.

The profile
does not establish ECMAScript conformance. Reference polyfills for declared
`Math.sumPrecise`, `iterator-includes`, `iterator-chunking` and `await-dictionary` tests are labeled `reference: "core-js"`
and never execute inside Ziran. Results whose count came from another engine
are labeled `reference: "jsc"` or `reference: "engine262"`.

Run `node tests/coverage/typescript/refresh.ts` first. Then
`python3 tests/coverage/javascript/refresh.py` rebuilds the full
inventory using the existing SHA-256-verified archive and source pins in
`conformance/sources.json`. Upstream test source stays in the external cache;
the inventory retains case IDs and links, not copied tests.

The [JavaScript page](https://ziran.run/coverage/javascript) ships a saved
local measurement in `website/site/coverage/javascript.html`’s
`#snapshot-data` and `website/site/assets/coverage/javascript/` JSON shards, with static cards and tables generated by
`website/scripts/site_reports.py`. It does not run tests or fetch new percentages live.
To measure all eligible files in this revision, run the following commands.

```sh
npm run coverage:javascript -- --limit 54293 --seed 262 --output /tmp/javascript-report.json
python3 website/scripts/site_reports.py update --report /tmp/javascript-report.json
```

This updates the report and the [coverage index](https://ziran.run/coverage).
Follow the [site workflow](../../website/site/README.md) to format, verify and deploy both.

The JavaScript runner captures exact compiler and runner preprocessing inputs and
the portable/reference bundle graphs before preparing its artifacts. It copies
the compiler, runner and native headers into scratch, builds the portable and
reference workers and native runtime once, then requires the source hashes to
match a second capture. Per-case native compilation uses the frozen headers.
The report embeds this validated capture, its SHA-256 and the frozen artifact
hashes, which must remain unchanged until the last case completes. The API
programs run from a frozen worker too. Once every Test262 worker has returned a
result, the run opens only frozen files, installed reference packages, system
headers and `conformance/collector.c`, so other checkout edits no longer stop it.
A program that reaches its time limit runs once more from the start with six times the
limit, because a busy machine also slows a correct program. It fails if it reaches that
limit too.

If the measured sources changed meanwhile, publish with `--archive` and a
`--runtime-revision` for the compiler and JavaScript module. The updater then
proves each measured file against the recorded Git revision. The updater
verifies this evidence even when unrelated checkout edits follow the freeze.
Reports without validated freeze evidence still require `--inputs` and exact
current source hashes. Other saved suite measurements are preserved.
Deploying the regenerated site is a separate operation. `coverage:publish`
uploads reports to Gitea; it does not update the saved page by itself.

## CUI binding

`npm run coverage:cui` checks the hash and public function list of the pinned
`modules/cui/cui.c` entry. It builds `cui/console.tsx` with the Ziran web
toolchain and Emscripten. Each case loads a fresh document in headless Chromium.
Cases check the rendered pixels, layout, accessibility roles and names, control
values and actions, focus, and text edits. A second surface displays the length
of the text received by the application. The denominator includes the Ziran API and upstream C functions, macros, types, fields and constants.
Refresh the pinned headers with `python3 tests/coverage/cui/refresh.py`.
When changing the binding, update `cui/inventory.json` with its commit, digest
and export links, and add behavior cases for new functions.

## Component behavior

`npm ci` installs the reference packages and Playwright Core. Install Chromium
on PATH or set `CHROMIUM` to the executable. Each case uses a fresh document in headless
Chromium. The runner bundles the reference components with React DOM once,
performs its clicks or input changes and checks the observations against the
case's expectations. A broken reference aborts measurement. The same component
body then compiles to ZX and runs with Ziran's web renderer. The mounting code,
imports and wrapper for stateful ZX children are specific to each renderer.
Compile failures and mismatches appear in the report. Browser counts include
only cases that compiled. Native UI behavior and full visual parity are outside
these measurements.

`node tests/coverage/components/refresh.ts` extracts the public production
exports of [React 19.3.1](https://cdn.jsdelivr.net/npm/react@19.3.1/cjs/react.production.js)
and the exports of the [Material UI 9.6.0 entry](https://cdn.jsdelivr.net/npm/@mui/material@9.6.0/index.mjs).
The inventories include unstable names, version metadata, React component and Children members,
JSX and compiler runtimes, and React DOM main, client, server, static and test utility exports.
Each suite verifies its installed entry's hash and package version. The lockfile
pins the renderer, styling dependencies and bundler. Ziran apps use the C99
implementations in `modules/react` and `modules/mui/material`.

## React Native comparison

`npm run coverage:react-native` runs the cases in `react-native/` as one compiled ZX
application in a window on a private virtual display. Each answer must equal the
one that React Native's own JavaScript gave, saved in `expected.json`. After changing
a case, record the answers again. `react-native/refresh.ts` explains how. It
needs a folder with the pinned React Native package and gives it a stand-in for the
Android host. Values that depend on the device, such as `Platform.OS`, are left out.

Ziran follows React Native on Android. What React Native has for iOS alone isn't part of
the target: `react-native/platforms.ts` finds it by name and by the `@platform ios` notes
in React Native's types, and `inventory.json` lists it under `excluded` with the reason.
Properties that are marked for iOS but that the Android code implements too stay in.
What the types offer on every system but Android never uses is left out as well.
`react-native/idle.ts` lists it, and recording the reference proves each entry again.

## Pinned definitions

- HTML uses the [11 December 2026 WHATWG snapshot](https://html.spec.whatwg.org/commit-snapshots/1c556c5897b7448c6dd1b9adc20305547168499a/).
  The refresh script verifies the single document's SHA-256 before reading it.
  `html/chapters.json` preserves the multipage names in existing case IDs.
  The conforming index supplies elements, attributes and event handlers; the
  contents index keeps parsing, forms, navigation, storage, workers and other
  specification sections in the matrix, including the obsolete-features chapter.
  Definition anchors supply DOM interfaces, members, events and dictionaries.
- CSS uses [W3C Webref 8.8.2](https://cdn.jsdelivr.net/npm/@webref/css@8.8.2/css.json).
  The consolidated format includes properties, selectors,
  functions, at-rules, descriptors and value types. It uses the latest definition
  in each specification series, including drafts. Prefixed compatibility
  features, explicit legacy aliases and superseded `clip` / `page-break-*`
  properties all count in the denominator.
- TypeScript uses the [7.0.2 AST schema](https://github.com/microsoft/TypeScript/blob/1e4744d68260a7cb91b62b12edc3f6a2187faaf1/tsc/internal/ast/kind_generated.go)
  and [ESNext declarations](https://github.com/microsoft/TypeScript/tree/1e4744d68260a7cb91b62b12edc3f6a2187faaf1/tsc/internal/bundled/libs),
  including their transitive base declarations. Base declarations remain part of
  modern JavaScript; their historical filenames do not select an old target.
  JSDoc/trivia and synthetic compiler markers are outside the source syntax
  inventory. Deprecated declarations, symbol keys, DOM declarations and the full
  pinned TypeScript conformance file list count in the denominator.
  Fixtures use strict checking, ESNext, ESM and bundler resolution. No older
  target, CommonJS or deprecated compiler options are used by the oracle.
  The emitted reference programs run in the same version-checked Node as
  Test262, pinned in [sources.json](conformance/sources.json). The host Node
  can have different built-ins. For example, Node 22 registers its disposal
  symbols under `nodejs.dispose` and `nodejs.asyncDispose`. The probes compare
  both the description and registry membership of every well-known symbol.
  Java and TypeScript share a frozen compiler, runner, portable bundle and
  native build inputs within each measurement. Each portable program runs in a
  fresh process. The report hashes all expected outputs and diagnostic codes.

- Lua: the [Lua 5.1 Reference Manual](https://www.lua.org/manual/5.1/manual.html),
  the version `docs/lua.md` targets. The inventory holds every language section
  of chapter 2, every alternative of the complete grammar in chapter 8, every
  metamethod, and every standard library function, table and variable in
  chapter 5. The C API, the auxiliary library and the standalone interpreter's
  options are recorded under `excluded`. The pinned LuaJIT 2.1.1737090214 shared library supplies the global
  and standard library tables including `bit`, `jit` and `ffi`.

- C: **C99 TC3**, Ziran's documented portable C target, from the
  [WG14 N1256 consolidated draft](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1256.pdf).
  The inventory contains every leaf section in clauses 5 (environment),
  6 (language) and 7 (library), including unsupported libraries and future
  directions. Annex B supplies separate function, type, constant and macro entries,
  including precision variants and the type-generic math macros.
  Refreshing it also requires Poppler's `pdftotext`.

Each `inventory.json` pins the version, primary source and SHA-256. The HTML digest
covers the entire standard. CSS covers the registry archive, whose published
integrity is also verified. The TypeScript digest covers the current AST enum
followed by sorted current library filenames and contents. Lua pins the manual,
the official 5.1.5 interpreter archive and the official 5.1 test suite archive.
Inventories follow
JSON Schema **2020-12** in
`inventory.schema.json`. They are checked-in reference data, not generated
application code. Running tests never fetches a newer baseline silently.

Regenerate with `npm run coverage:refresh`. Change the commit and digest in
`refresh.py` together to adopt another HTML snapshot. Review chapter boundaries
and all changed feature IDs. CSS changes require selecting a Webref version.
To change the reference
TypeScript release, first update the exact `typescript-reference` development
dependency and lockfile. Verify the release commit and package Git revision in
`typescript/refresh.ts` before refreshing. The independent 7.0.2 checker is the
test oracle. Unsupported constructs remain failures.

Ziran's C frontend reads a subset of standard library types from declaration
data generated separately from Microsoft's [TypeScript main snapshot](https://github.com/microsoft/TypeScript/tree/9cb19ed126c7a88004cb64ef52b2ecbf26f56b42/tsc/internal/bundled/libs).
Run `node tools/typescript-library.ts /path/to/tsc/internal/bundled/libs` to
regenerate it. The tool checks a digest of the 94 transitively referenced files.
It flattens inherited declarations and mapped properties into structural types.
The C compiler parses and checks these types without a TypeScript dependency.
A type declaration supplies no runtime object. Executable cases still require
working implementations on every backend.

## Reading results

Every inventory row is `pass`, `fail` or `untested`. A row passes only its
registered cases; this does **not** certify all behavior of that feature.
The report separates case pass rate, inventory features exercised and remaining
untested features. These denominators are explicit and change with baseline
refreshes. A section index or an AST-node list is not an exhaustive list of every
normative assertion. **Full standards conformance is not established**, even if
all currently registered cases pass.

Ten informational sections, including the acknowledgments and IPR, have no
executable API. Their `reference-fragment-*` cases parse the heading and opening
paragraphs of the pinned [WHATWG standard](https://html.spec.whatwg.org/commit-snapshots/1c556c5897b7448c6dd1b9adc20305547168499a/)
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)). The expected DOM
serialization comes from html5lib. These cases measure document parsing only.
The `api-*` cases run web API programs directly in Ziran. A missing browser
global fails the case before any dependent method can run.

HTML tests the native editor's UTF-16 maxlength and selection replacement, the
numeric models used to display ranges, progress bars and meters, and the native
form rules for explicit ownership, implicit submitters and disabled fieldsets.
The form cases exercise the same tree algorithms used by the native UI adapter.
Every input state is checked for its role in implicit submission, both as the
initiating field and as a second control. These assertions do not cover each
input type's editor or validation rules. Additional cases check associations
that supersede an ancestor form, disabled submitters and meter thresholds.
The document cases run the native `ziran inspect-html -` entry and compare the
resulting tree with expected document, element, attribute, text, comment and
processing instruction nodes. They exercise UTF-8 input, character references,
raw text and RCDATA, implied HTML, list and table structure, and text foster
parenting. A separate C probe exercises `html_fragment_parse` with table, row,
cell, column, form, HTML, head, raw-text and RCDATA contexts, and checks parent
links before serializing the result. Fragment input retains its initial BOM and
does not recognize a context element's apparent closing tag as an end tag.
Serialization cases cover escaping, void elements, raw text, comments, doctypes
and processing instructions. Every element in the conforming index has a native
case. Element cases check tree construction or input behavior, not all element
APIs. DOCTYPE cases distinguish missing and empty identifiers, null replacement,
quoted and malformed declarations, and preservation of following markup.
The inspector emits `publicId` and `systemId` when supplied. Quirks mode and
rendering differences between document modes are not measured.

The markup probe also calls `html_reflected_property` on parsed elements.
It reads strings, booleans, signed and non-negative integers, clamped spans,
nullable and enumerated properties, inherited translation and default tab
indices. These getters cover the initial tree only. They do not resolve URLs,
run setters, load resources or calculate layout. In Chromium, 217 of the 224
property comparisons matched. For the other seven, the cases use the standard's
heading and color input properties and the
[default eager loading state](https://html.spec.whatwg.org/commit-snapshots/1c556c5897b7448c6dd1b9adc20305547168499a/#lazy-loading-attributes).

`inspect-html` records an `eventHandlers` map for recognized inline declarations.
The source stays in `attributes`. Cases check the parsed source and declared
[event type and target](https://html.spec.whatwg.org/commit-snapshots/1c556c5897b7448c6dd1b9adc20305547168499a/#event-handlers-on-elements,-document-objects,-and-window-objects)
on both a `div` and the `body`, including handlers reflected to an active window.
This describes declarations only. The native parser has no active window and
neither compiles handler code nor dispatches JavaScript events. Chromium exposed
84 of the 89 indexed declarations in a live document comparison. The cases for
`onbeforematch`, `onpagereveal`, `onpageswap`, `onrejectionhandled` and
`onunhandledrejection` follow the standard where this browser did not expose them.

With scripting disabled, head `noscript` handles metadata separately from
body content. The parser also resolves initial `selectedcontent` in connected
documents, including disabled groups, list sizes, explicit selection and nested
markup. It does not implement later scripted mutations. For `multiple`, the
[Living Standard](https://html.spec.whatwg.org/commit-snapshots/1c556c5897b7448c6dd1b9adc20305547168499a/#the-selectedcontent-element)
requires copies of every option. The installed Chromium's experimental behavior
instead wraps selected children in divs. The other new element, selection and
doctype examples matched Chromium's inert parsing.

Script parsing covers escaped and double-escaped
HTML comment-like text, appropriate end tags, case folding, delimiter recovery,
null replacement and EOF in each escape phase. The expected trees come from
inert Firefox document and detached-fragment parsing; these cases do not execute
scripts. Randomized comparisons retain the standard's null-discard rule in data
after a malformed tag opening, where Chromium instead inserts a replacement
character. Formatting cases cover reconstruction after implicit paragraph, list and block closure, adoption of misnested inline and block tags,
repeated anchors, attribute-preserving clones, the three-identical-entry limit,
and cell, caption and embedded-object markers. Their expected trees were checked
against Chromium. Template cases check detached content fragments, nested content,
head and body placement, table insertion contexts, EOF recovery, and isolation of
form pointers and active formatting. The inspector exposes template content as a
separate document fragment, and serialization walks it without changing DOM
parent links. Form-end regressions cover implied paragraphs, scope barriers,
inline descendants and nested forms in templates. Their browser comparison enables
Chromium's `CorrectTemplateFormParsing` feature, which implements the current
WHATWG form-end rules; Chromium's older default behavior differs on malformed
template forms. Declarative shadow roots, template patching, foreign content, DOM
APIs, constraint validation, submission encoding, navigation and multimedia remain
outside this evidence.

CSS tests Ziran's actual native declaration and selector engine in `src/ui/css`.
Assertions check computed style fields, not browser CSS, including interaction
pseudo-classes and inherited, scoped custom properties. Layout, rendering and
the complete value grammar still need dedicated coverage cases.
Author priority cases cover important rules versus specificity and source order,
inline declarations, shorthand/longhand interactions, custom-variable inheritance
and quoted/commented declaration boundaries. These cases do not cover other
cascade origins or layers. A stylesheet fixture may supply a sixth tuple entry
for the target element's inline style.
The font probe shares the production family parser and bounded stack registry.
Platform face availability and shaping remain untested. The separate property-recognition
percentage counts implementation branches only; partially supported properties count as recognized.

Separate native probes exercise the production typed numeric evaluator and
motion declarations. Numeric assertions include unit conversion, nested math,
invalid dimensions and finite result checks. Motion assertions include time
values, cubic Bézier and step easing, piecewise `linear()` interpolation,
discontinuities, extrapolation and animation/transition longhands. These are
parser and timing-model checks; they do not establish rendered animation or
complete support for every value. The current linear easing parser accepts up
to 64 control points.

The gradient probe samples the production linear/radial/conic image module,
including repeat periods, positions, hints, hard stops and premultiplied sRGB
or linear-light interpolation. Computed-style fixtures cover a single gradient
background image, shorthand reset, custom variables and final currentColor.
X11 and Android paint that sampler in bounded tiles. These fixtures do not
certify background layers, URL images, background sizing/origin/clip, all color
spaces or every degenerate radial shape. The zero-period repeat fixture follows
CSS Images 3's average-color rule; Chromium currently renders its final stop.

The border module resolves physical/logical elliptical radii, overlap scaling,
line styles and opaque border colors in the production cascade. X11 and Android
share the bounded tile painter, including rounded background clipping, double,
dotted/dashed and shaded borders. Fixtures sample this painter as well as
computed radii and styles. Logical inheritance follows CSS Logical 1 section 4;
Chromium currently inherits physical counterparts when writing modes differ.
Raster antialiasing and dash spacing can differ from browsers. Widths are limited
to 255 pixels and radii to 32767 units; these cases do not certify border images,
translucent border colors, native widget appearance, or the complete box model.

The separate corner module adds convex corner clipping (round, bevel, square,
squircle and nonnegative superellipse parameters), physical/logical shorthands,
inheritance and atomic rejection of unsupported values. Concave shapes, precise
constant-width offsets for nonround borders, shaped shadows and child clipping
remain outside this evidence.

The shared syntax probe checks token kinds and decoded values, including
comments, hexadecimal escapes, UTF-8 identifiers, number boundaries, strings,
URLs and error recovery. Declaration names and typed numeric functions use
the same identifier and number readers. Token cases measure this lexical
layer; they do not certify the corresponding higher-level property grammar.

Logical-property fixtures run through the production cascade and cover sizes,
margin/padding, border widths/colors, and overflow axes. All five writing modes
are exercised with both text directions; cascade ordering, important values,
variables, inheritance across differing axes, and invalid pair rollback have
separate assertions. Writing mode and direction currently control computed
logical mappings; vertical glyph shaping and bidirectional text layout remain
untested. Percentage min/max-height constraints remain unsupported, including
inheritance that would require them. Grammar fixtures exercise the named
alternative in the native engine, without claiming every member of a union.

The shared native color module handles named/hex colors, RGB/HSL, HWB,
Lab/LCH, OKLab/OKLCH, predefined RGB/XYZ spaces, and sRGB/sRGB-linear mixing.
It feeds declarations and shadows, resolving currentColor from the final text
color cascade. Independent reference cases cover colorimetric conversions,
alpha premultiplication and normalization, malformed syntax and recursion
limits. Matrix conversion assertions allow one 8-bit channel step. Native
output clips to 8-bit sRGB; this does not certify perceptual gamut mapping,
relative colors, all interpolation spaces, or alpha text rendering.

The declaration and selector cases pair a valid Webref example with an invalid
control in separate `@supports` rules. A width of 37 pixels means only the
valid rule applied. A width of 3 means neither applied and 91 means the invalid
control matched. Functions and value types are queried in a property that
accepts them. These cases test advertised support, leaving rendering unverified.

`css/productions.ts` checks paired acceptance and rejection against the native
component-value parser. Rule cases check the prelude, terminator and balanced
block. Descriptor cases check values in the enclosing rule's namespace. These
are grammar checks. Parsing a draft, print or font rule does not demonstrate
layout, pagination, resource loading or painting. The stylesheet cases exercise
live application of `:has()`, `@when`, `@else` and `first-valid()` separately.

Media recognition cases use [three-valued logic](https://www.w3.org/TR/mediaqueries-4/#evaluating)
to avoid assumptions about host preferences. Exactly one of a valid query and
its negation must match. Neither polarity of a query with an invalid value may
match. Width and height controls exercise both outcomes on the fixed viewport.
Separate cascade cases check computed widths for nesting, child positions,
layers, scope boundaries, registered properties, functions and containers.

Conditional-rule fixtures exercise native `@supports` declarations, `not`,
`and`/`or`, parenthesized conditions, general-enclosed expressions and nested
media/supports groups. Declaration queries reuse the native value parser;
font queries validate syntax without contacting the active font host.
`selector()` advertises the integrated matcher subset: type, universal,
class/ID, attribute, state, root/scope, child/descendant, `:where()` and backdrop
selectors. Structural and sibling selectors, `:is()`/`:not()` and other pseudo
elements are not advertised by this capability interface yet.

TypeScript type-only cases check valid and invalid uses of individual declarations
against the pinned checker and Ziran. These cases do not claim runtime behavior.
Executable TypeScript cases first compile and run with the pinned reference checker and
Node. Their expected output is checked before testing Ziran. Each supported
fixture then runs through the C ZX interpreter, generated native executable
and portable JS ZX interpreter. A case passes only when all three agree with
the reference. Separate negative cases require both type checkers to reject an
invalid program with the same diagnostic code. A host browser's HTML/CSS engine
supplies no native-coverage credit.
An invalid oracle fixture or unavailable tool is a runner error, not a pass.

C fixtures cover the indexed sections, including library features outside the
portable target. The two diagnostic fixtures require a relevant compiler error.
The future-directions cases exercise existing language forms and user names
near reserved namespace boundaries. The stream cases read a fixed line from a
fresh file per process. A deliberate abort requires `SIGABRT`. Other executable
cases require normal success. The suite freezes the compiler, ZX runner,
portable worker, native headers and preprocessed native runtime before
comparing cases. Its report hashes
those artifacts and the host-reference observations, and rejects changes to
the frozen artifacts or live C99 headers and fixtures. The native harness
compiles the ZX core once per suite and links each generated program separately.

C cases compile and run first with the system C compiler (`CC`, default `cc`),
using `-std=c99 -pedantic-errors -O0` and the system C library. Well-defined
fixtures use assertions and output comparisons, then run through Ziran's C99
frontend in the C ZX interpreter, generated native executable and portable
JavaScript ZX interpreter. Each backend must propagate an assertion canary
before cases can pass. Missing language/library support remains a failure;
untested sections stay unknown. These results do not measure host C compilation
or establish C99 conformance. Fixtures avoid assuming host and portable `long` or pointer sizes match.

Lua 5.1 manual cases run first with the official Lua 5.1.5 interpreter.
LuaJIT extension cases, including BitOp, run in fresh states of the same
`libluajit-5.1.so.2.1.1737090214` used to collect their names. The runner
requires a probe for every inventory entry. For the stock interpreter it
downloads its pinned archive once, verifies the SHA-256 and builds it in
`~/.cache/ziran/coverage`. The interpreter's standard output and exit status
are the expected result, and a case it rejects is a runner error. Each case is
compiled once. The image then runs in the C interpreter (`ziran run`), as a
generated native executable, and in the browser C/Wasm runtime using the same
web builder and native bridge as a browser package. The browser module runs in
Node without a display. Native cases use the production LLVM IR
emitter, embedded images and entry functions, with distinct symbol names in one
batch executable. The runtime and Lua provider compile once per measurement;
each case executes in a fresh process and has its own working directory.
Environment cases configure the oracle, native process and Wasm libc explicitly,
including empty values and Lua's `;;` default-path expansion. A case passes
only when all three match the oracle. Library cases check the function's
behavior. The wording of library error messages has a case of its own. Cases
adapted from the official test suite name their source file and keep its MIT
license in `lua/cases.ts`.

Add independent behavior cases in the relevant `cases.ts`, referencing existing
inventory IDs and normative definitions. Keep missing behavior visible; do not
shrink the inventory to inflate percentages. Use current upstream WPT/Test262
cases as the reference when extending behavioral coverage, and retain their
licenses if importing their source. For Lua, use the official Lua 5.1 test
suite.

## Published reports

`npm run coverage:publish` runs every inventory suite and uploads the full matrix to
the Gitea generic package registry. Published reports are readable without a
token. Publishing needs the package token from `ZIRAN_GITEA_TOKEN` or
`~/.config/ziran/package-token`, and never prints it. It refuses to publish
when `src`, `tests/coverage`, `ziran`, `Makefile` or `package*.json` differ
from `HEAD`, or when `HEAD` is not on `origin/master`.

```text
https://git.waozi.xyz/api/packages/ziran/generic/coverage/<commit>/report.json
https://git.waozi.xyz/api/packages/ziran/generic/coverage-index/<generation>/index.json
```

`<commit>` is the full root commit that was measured. A newer measurement of the
same commit replaces its report. Every publish writes the next index generation
(1, 2, 3, …), so readers probe upward until a 404:
`{"format": 1, "reports": [{"commit", "generated_at"}, …]}`, newest first.

`report.json` is the same document that `--output` writes:

- `format` (1), `standards_conformance` (`"not established"`), `generated_at`
  (ISO 8601) and `commit`.
- `suites[]`, one per selected inventory suite, including `javascript`:
  - `name`, `inventory_version`, `sources[]` and `excluded[]`.
  - `summary`: `features`, `tested_features`, `untested_features`,
    `tested_feature_percent`, `cases`, `passed`, `failed`, `case_pass_percent`
    and `inventory_complete`; JavaScript adds `unresolved` when nonzero. `backends` holds each backend's `passed` and
    `failed` case counts.
  - `categories`: per inventory category, `total`, `tested`, `passing`,
    `failing`, `untested` and `tested_percent`.
  - `recognition`, for CSS only: `metric`, `recognized`, `total`, `percent` and
    `names`.
  - `sampling`, for JavaScript: `seed`, `limit`, `selected`, `eligible`,
    `excluded_files` and a description of the file-count metric. Exclusion rows
    retain their file `count`.
  - `results[]`: `id`, `feature`, `status` (`pass`, `fail` or `unresolved`),
    `detail` for failures or unresolved references, and `backends`, which maps each backend to `pass` or `fail`.
  - `features[]`: the inventory row plus `status` (`pass`, `fail` or
    `untested`) and its `cases`.

Backend keys:

- HTML and CSS: `native`.
- TypeScript, JavaScript and Lua: `zx` (the C interpreter), `native` and `portable`.
  `portable` runs the JS interpreter for TypeScript/JavaScript and the browser C/Wasm
  runtime for Lua. A program that does not compile has `compile` instead
  (`compiler` for JavaScript). JavaScript results retain the expected assertion
  count and label any `reference: "core-js"` use.
- TypeScript negative cases: `reference` and `ziran`.

Current frontend cases also exercise logical-operator result types, indexed
property/array/tuple types, sequential object predicates, short-circuit guard
alternatives and narrowed const values captured by declared functions. Negative
cases keep unsafe assignments, missing indexed properties, widened array element
types and missing interface index signatures visible. These cases do not certify
all TypeScript flow analysis, indexed access or inference rules.

The grid fixtures exercise the production bounded track parser, track sizing,
placement and cascade modules. Native layout uses the same lists and placement
results, including spans and their interior gaps, implicit tracks, row/column
flow, dense packing, fixed and fractional rows, and item alignment. The current
bounds are 64 tracks per axis and positive numeric lines/spans. Named lines and
areas, negative lines, auto-fill/auto-fit, subgrid, masonry, baseline alignment,
and complete intrinsic sizing for complex spanning content remain untested and
unsupported. These fixtures establish the listed behaviors, not full Grid
conformance. A private native window and independent Chromium geometry checks
also validate representative rendered placements.

The structural selector fixtures exercise child/type positions, bounded An+B
arguments, adjacent and general siblings, inherited language ranges and explicit
LTR/RTL direction. Native trees fill the sibling links and counts after building;
computed styles and custom-property scopes include the observed sibling inputs.
Pointer changes invalidate related styles, including nested `:is()`/`:not()`
arguments. Direction inferred from `dir=auto`, the `of <selector-list>` extension
of `:nth-child()`, namespaces, and relational `:has()` remain unsupported. The
registered selector cases do not certify the complete Selectors grammar.

The modular background painter exercises one gradient image layer: physical and logical position/repeat controls, auto/length/percentage sizing, round/space tiling, and border/padding/content origin and clipping. The shorthand resets its longhands atomically. Attachment is limited to scroll; fixed/local, URL images, multiple layers, blend modes and text clipping are rejected and are not claimed. Gradient cover/contain fill the positioning area because gradients have no intrinsic dimensions.

Font-family fixtures use the same bounded parser and stack registry as the live ZX host, including quoted commas, decoded strings, multiword names, reserved-word rejection, deduplication and inheritance. Font shorthand exercises size, line-height, style and weight resets; keyword sizes and relative sizes feed the final em pre-pass. Native font selection remains delegated to the platform; these cases do not claim shaping or installed-face coverage. Small caps, width variants and system-font shorthand are rejected.

Outline declarations reuse border parsing and shared raster painting, preserving width/style/color independence, offsets, inheritance and atomic rejection. Solid, double, dotted, dashed and relief edges are available within the existing border limits; automatic UA outlines remain separate. Shadow component lists feed the existing three-layer outer-shadow painter; offset determines layer count and other lists repeat. Inset shadows are rejected, and outset-only position validation is not counted as an exercised feature. Text decoration longhands retain underline/strike painting, including explicit black versus currentcolor; overline, decoration styles and translucent decoration colors remain unsupported.

Computed keyframe fixtures inspect production frame offsets and merged opacity/width values. Grammar cases exercise keyframe-qualified lists, conditional rule lists, declaration-containing style blocks, var arguments, gradients as images, conic angle/percentage stops and unitless zero. They establish those subsets only: they do not claim complete CSS Syntax, nested conditional declarations, page rules or arbitrary at-rule lists. The pinned 1,786-feature denominator is unchanged.

## Compatibility inventory

`npm run coverage:compatibility -- --ui-report /absolute/path/ui.json` combines a named UI report with current export and native inventories. The UI report must match the pinned sources and feature identifiers. The command prints the report revision because the SDK checkout may have changed. Omit the report to leave UI behavior unmeasured. Use `--json` for details or `--require-complete` to fail on any missing or unverified coverage.

The upstream references are React Native’s public declarations and React DOM production entries. Ziran builds the C99 entries registered in `modules/react/zx-package.json` and counts only the root exports in each compiled ZX image. Editor declarations do not affect the result. Run `node tests/coverage/components/refresh.ts` and `node tests/coverage/compatibility/refresh.ts` to regenerate them from the locked React packages and pinned React Native archive. Unverified names and declarations stay Untested. The inventory records exclusions and file hashes. Exposed names count only matching entry points. They do not establish prop, event, platform or lifecycle behavior. Missing counts absent names for these two inventories and unverified entries for behavior inventories.

The native inventories are scoped to the installed SDK and toolchains. Android uses the public and protected SDK declarations. The NDK count covers defined external symbols per system library for the four Android ABIs at API 35. Linux covers syscall numbers in the x86-64, x86 and x32 UAPI headers. Windows covers import symbols per x86-64 MinGW-w64 archive. These are different units and cannot be added into an overall percentage. NDK and Windows behavior counts start at zero until runtime cases exercise the entries. Linux runs `compatibility/linux-cases.c` through the production interpreter and native compiler. A syscall ABI entry passes only when every registered case passes in both paths. The host run measures x86-64 LP64. Use `--linux-guest` for x86-64, i386 and x32. Successful cases cover their specific assertions, not every flag or privileged operation.

Use `ANDROID_HOME` for the Android SDK, `LINUX_UAPI` for the Linux include directory and the `x86_64-w64-mingw32-gcc` and `x86_64-w64-mingw32-nm` tools on PATH. The NDK runner uses the Linux x86-64 toolchain. For the NDK, Windows and Linux commands, pass `-- --symbols` for the complete list. Use `-- --refresh-pin` only when reviewing a toolchain change.

`npm run coverage:linux -- --linux-guest --report website/site/assets/linux-coverage.json` refreshes
Linux behavior evidence for the site; `python3 website/scripts/site_reports.py render`
updates its card and searchable drill-down. The report preserves all pinned
ABI entries, per-executor assertions, source hashes, boundary checks and the
running kernel version. Malformed pointer descriptors and inexact integer
arguments must fail before reaching the kernel. `--inventory-only` enumerates
symbols without executing behavior. `--generate-linux-table` regenerates the
native name lookup from the reviewed Linux pin without running cases.

The three-ABI measurement requires KVM, `qemu-system-x86_64`, `cpio`, a static
BusyBox (`LINUX_BUSYBOX`), Clang, GCC multilib with i386 and x32 development libraries,
and a kernel with IA32 emulation and x32 support (`LINUX_KERNEL`, defaulting to
`/boot/vmlinuz-$(uname -r)`). `LINUX_CFLAGS_32`, `LINUX_CFLAGS_x32` and
`LINUX_CFLAGS_64` may specify the toolchain's include and library paths.
The diskless guest boots with `syscall.x32=y` and uses loopback, tmpfs, an
ext4 quota volume and swap on disposable RAM disks. Install `mkfs.ext4` and
`modprobe` on the build host. For an unpacked guest kernel set `LINUX_MODULES_ROOT`
to the directory containing `lib/modules` and `LINUX_MODULES_RELEASE` to the
matching release. The guest loads its own `brd`, `ext4`, `quota_v2` and `ts_kmp`
modules. The runner records the hashes of the kernel, modules and BusyBox.

After the behavior cases a guest-only filter reports syscall numbers for tagged
calls without executing the operations. Probe return paths compare named and
numeric calls in child processes. Both executors must match the pinned ABI
numbers. Dispatch evidence never contributes to the behavior score.
Only the guest runs the namespace, mount, hostname and chroot cases. Each
architecture runs both a static headless ZX interpreter and an executable
compiled from the same image. The malformed argument checks run on the host.
