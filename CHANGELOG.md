# Changelog

## [Unreleased]
- TypeScript page scripts can traverse node lists with item(), forEach(), tree walkers and node iterators.
- Web views reuse text measurements to lay out repeated labels faster.
- Small finger movements and nested scrolling reuse the current UI tree when controls and measured content stay unchanged.
- Page scripts receive window resize events and media query changes when a viewport changes size.
- Python regular expressions expose flag operations, exception notes and formatted error arguments.
- Use TCP and UDP over IPv4 and IPv6 with `ziran/tcpip`. Normalize addresses and check CIDR membership with `ziran/ip`.
- Page and worker scripts can identify message ports, combine abort signals, set timeouts and handle the original cancellation reason.
- Desktop click targets show a hand over nested icons and labels, and text fields show an insertion cursor.
- Android foreground services can keep app timers running while the window is hidden. Desktop apps keep running through native library updates.
- Fixed-height rows stretch items in one pass. Wrapped rows keep their captions and images when earlier items stretch.
- Android gives queued touches priority over idle frames and further timer callbacks. Scrollbars follow fast flings and fade on the render thread without redrawing the list. Fast scrolling batches thumbnail updates and resumes normal frame pacing after GPU stalls.
- Swipes scroll the right list even between buttons. Fast flings use more painted rows near its ends and let the renderer sleep at the boundary. Rounded thumbnails draw faster. Scrolling reuses unchanged photo tiles and paint order between frames. Small control updates reuse unchanged styles, parse relative selectors once per search and skip unrelated pointer, text and dropdown work.
- Refresh the Jungle Academy application benchmark for the current library: startup, first interaction, chapter-grid scrolling, total interaction and peak memory, measured for the interpreter and native AOT execution modes of the same compiler, and the same scenes on a Moto e6 play through the device AOT package.
- The portable spreadsheet engine joins the SDK as `ziran/spreadsheet`, with formulas, looks, undo, charts and `.gnumeric`, `.xlsx`, `.ods` and CSV files.
- ZX Runner opens `.zx` files directly on Linux, Windows, Android and the web. Its Linux driver builds independently with bundled providers and supports Ubuntu 24.04 font libraries. Linux apps show their own icons or the capybara mascot in launchers, docks and windows and support floating popovers and startup text measurement. Games can reopen embedded views and no longer require X11 picture dragging.
- Android displays AVIF pictures and 3D textures on older devices and handles painted canvas labels without crashing.
- Android scans new text and emoji images faster on ARM devices.
- Lists reuse unchanged rows, skip redundant width calculations and check ancestor styles only when needed.
- Android apps can keep a custom launch layout visible until the first updated screen is ready.
- Vertical fades use a single texture column where possible, reducing first-swipe stalls on Android.
- Controls re-enable correctly when a reactive disabled setting changes to false.
- Carousel swipes skip unrelated focus styling and duplicate frames and reuse animated image groups, fixed controls, property text and styles across large themes. Background page preparation yields to touch and animation.
- Android decodes neighboring carousel layers off the UI thread and prioritizes them over speculative icons.
- Word text preserves special hyphens and positional tabs and omits hidden runs. PowerPoint text includes explicit character bullets. Both readers expose formatting and chart properties and can check XML placement and typed fragments.
- Large documents use less memory when opened and saved on Android and Linux.
- A prepared page warms its pictures on the graphics card before anyone shows it, so the first frame does not wait for shaders and uploads.
- Mobile web apps can take photos without switching away from the browser.
- Android apps can import 10- and 12-bit HEIC photos offline on older phones.
- Windows apps scroll in the correct wheel direction, commit memory as content grows and release scene tables on close.
- Windows builds package DLLs, icons and publisher details and reuse unchanged code.
- Android saves pending edits on backgrounding and opens the right screen from a reminder.
- Android builds reuse Java and native code. Quick taps respond sooner and large lists scroll more smoothly.
- Linux apps can exit safely during window creation. Dark controls stay readable on a light desktop.
- Web apps start on older browsers and support file choosers, downloads, right-click, scrolling and Escape.
- Web builds select the appropriate engine and explain when a page needs native modules.
- Arabic and Hebrew text, mixed-direction selections and the caret follow Unicode bidirectional rules.
- CSS grids, flex layouts, overflow, sticky positioning and text wrapping match browsers more closely.
- Dialogs focus the first field where appropriate. Controls keep focus and edits through layout changes.
- React DOM and React Native improve accessibility, animations, gestures and timers.
- `onFrame` can request a repaint without rebuilding the layout. Static 3D content redraws less often.
- Native pages support more DOM events, workers, stylesheets and media queries.
- JavaScript supports variable-length regex lookbehind, typed array spreads and more standard error cases.
- TypeScript narrows overloads more accurately and handles assignments through callbacks and loops.
- Native string, array, dictionary and repeated function operations are faster.
- Python adds more numeric, collection and string methods. Lua coroutines work again on the web.
- Native C calls through functions, pointers and sorting callbacks run faster.
- Rebuild older images for the new language adapters and shared public type tables.
- Windowless apps can use timers and storage. Unresolvable waits and failed async entry points report errors.
- Native builds check shared headers once per pass. Builds share package files and check generated declarations for lost type information.

## [0.11.0] - 2026-12-13

- Compile an experimental subset of Java directly to ZX. Try [Petal Catch](https://ziran-lang.org/docs/libgdx) with the shared math and libGDX bindings. Running the game requires no JVM.
- Use Java array initializers, enhanced loops, switch expressions, numeric casts, text blocks and simple generic classes. The [Java guide](https://ziran-lang.org/docs/java) explains the supported forms of overloading, boxing, lambdas and class checks.
- Translate a saved ZX image into C with the standalone `zx2c` tool. Java, TypeScript, JavaScript, Lua and C programs share the ZX execution model.
- Explore separate [Java](https://ziran-lang.org/coverage/java) and [libGDX](https://ziran-lang.org/coverage/libgdx) reports. The [coverage page](https://ziran-lang.org/coverage) links to individual failures, identifies overlapping TypeScript checks and shows SDK and platform results.
- See multiple TypeScript errors in one run, including uninitialized fields, implicit parameter types and reads before assignment. Material controls expose consistent accessible names, and CSS scale factors accept percentages and reject lengths.
