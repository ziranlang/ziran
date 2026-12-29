# Changelog
## [Unreleased]
- Drain Python FIFO queues faster and validate timeouts and nonblocking arguments before changing queue contents.
- C builds use ZX byte comparisons for direct `memcmp` calls and write instruction operands in batches.
- Support legacy WebKit flexbox, layout, transform, background, animation and transition aliases, fix attribute matching and speed up queries, grid layout and horizontal gradients.
- Use Go slice views, map lookups and updates, multiple results and floating-point division in multi-file Go programs and check portable ZX support for 364 functions across 15 standard packages.
## [0.12.0] - 2026-12-28
### Highlights
- Rebuild older `.zx` images, then open them with ZX Runner on Linux, Windows, Android or the web.
- Build Kotlin and Compose apps, use more Android classes from Java, and access more of the Python and C99 standard libraries.
- Package Windows apps with `zx2exe` and use Android widgets, alarms, Bluetooth, camera and health data.
- Edit spreadsheets with charts and pivot tables. Web and React apps gain more consistent layout, gestures and accessibility.

### All changes
- Compile single-file Go programs and compare examples for all 166 Go grammar rules with Go 1.27.4 on three executors.
- Check Pascal Script coverage for `.ps` and `.script` programs in the language catalog.
- Rebuild older `.zx` images for the new language adapters and shared type tables.
- Open `.zx` files directly with ZX Runner on Linux, Windows, Android and the web.
- Compile Kotlin programs and scripts to ZX, including coroutines, collection operations and Android callbacks.
- Compose screens keep drafts, navigation and scroll position across rotation and process restarts.
- Compose supports keyed lists, camera previews, code scanning, safe areas and interactive dialogs.
- Android apps can schedule jobs, alarms and reminders, update widgets and run timers in foreground services.
- Android adds Bluetooth GATT, recording and playback, Health Connect access and sleep tracking.
- Android opens AVIF and high bit depth HEIC photos on older phones and shows 3D canvases on the first frame.
- Android builds reuse Java and native code. Apps can keep a custom launch screen until content is ready.
- Long lists and photo grids reuse layouts and textures, respond faster to taps and scroll smoothly during uploads.
- Swipes reach the right list over buttons and sliders. Carousels follow the finger and preload nearby artwork.
- Screen readers track focus on Android and Linux. Password fields expose their labels and keep values private.
- Arabic and Hebrew text, mixed-direction selections and caret placement follow Unicode bidirectional rules.
- CSS grids, flex layouts, gradients, sticky elements, wrapping and form controls render more like browsers.
- Dialogs focus and submit the right fields. Controls respond to changes in disabled state and pointer shape.
- React DOM and React Native improve accessibility, animations, gestures and timers.
- `onFrame` can repaint without layout. Retained 3D scenes reuse geometry and pause hidden animations.
- Native pages support more worker and DOM events, media queries, selections, parsing and WebGL operations.
- Linux page workers initialize their libraries before loading globals. Windowless tools can use timers and storage.
- Browser apps start on older browsers and support file selection, downloads, clipboard reads and mobile photos.
- Web builds select the engine automatically, include time zones and explain when a native module is required.
- The web reader supports current ZX images, including raylib and raygui programs that use browser services.
- Linux apps show their icons, support popovers, exit safely at startup and report X11 move and link drops.
- On repeat launches, ZX Runner on Linux reuses a verified index of functions that call host services.
- Windows builds package DLLs, icons and publisher information. Set `renderer = "cpu"` to run without ANGLE.
- Windows apps display SVG and bitmap icons at startup, scroll correctly and free scene data on close.
- Java adds reflection, generics, exceptions, overloaded callbacks and qualified byte buffer factories.
- Java programs can extend Android framework and XML classes and compare ICU versions.
- Android coverage includes timed SDK tests and NDK comparisons on ARM64 hardware.
- C99 adds alignment, file and memory operations, scheduling, DNS and regular expressions on supported hosts.
- C programs copy whole file blocks, preserve flushed output on exit and skip unused prototype libraries.
- Python adds compressed streams and archives, CSV dialects, package discovery and file management with `shutil`. Custom archive writers follow CPython’s callback order. Missing inputs report the path and leave readable archives.
- Python supports more socket protocols, asyncio transports, XML processing, logging and command-line parsing.
- Python expands Unicode, regular expressions, numeric conversions, enums, collections and testing support.
- TypeScript checks frozen values, returns, overloads and collections more precisely and narrows iterator results.
- JavaScript supports variable-length lookbehind and more URL, promise, typed array and browser APIs.
- Lua coroutines work again and counted method calls run faster.
- Edit spreadsheets with formulas, charts, local pivot tables, undo and `.gnumeric`, `.xlsx`, `.ods` and CSV support.
- Large documents use less memory. Word preserves special text and PowerPoint exposes bullet and chart details.
- Use `ziran/tcpip` for TCP and UDP over IPv4 and IPv6, and `ziran/ip` for DNS, discovery and messaging.
- Native builds reuse headers, C tokens, package imports and verified links. Arithmetic and repeated calls run faster.
- Check jq filters against jq 1.7 and compare language, UI, platform, time and file format APIs with reference results.
- Explore updated guides, ZX byte maps and benchmarks for Shovey, Jungle Academy and native and self-hosted compilers.
