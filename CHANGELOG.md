# Changelog

## [Unreleased]

- Python, TypeScript and other programs that end within a second start running compiled functions after some launches with `ziran run`.
- A web app that fails on its first screen now closes fully. It no longer catches clicks meant for the page around it.
- Apps with much data stop for less time while memory is cleaned up. Freeing happens in small steps, and on Linux and Android several processor cores share the search.
- Radial gradients draw much faster on ARM. A small glow behind a full page took two seconds on a Pixel 4a and now takes under 0.1 seconds. Large glows are four times as fast again on 32-bit phones.
- TypeScript web pages that use `globalThis` and `Function` start again. They stopped with a stack overflow.
- `ziran cc` runs short loops without counters, keeps nested sums in vector registers and compares short strings in place.
- Scroll areas with rounded corners or sticky headers move without a new layout. CPU rendering keeps moving them at fractional display scales.
- On Linux, the cursor changes over buttons and text fields in every window of an app, not only the first one.

## [0.14.0] - 2026-12-31

Ziran can now build its own Linux compiler from C with `make SELF=1`. The same ZX app can open several desktop windows and route keyboard input to the one in focus. This release also expands ARM assembly support, CSS layout and the standard libraries available to Python and Go programs.

### All changes

- `ziran cc` builds Linux programs without an external compiler, assembler or linker. `make SELF=1` replaces `make FTLC=1`.
- Optimized C builds combine independent loop iterations, fold byte comparisons and avoid redundant switch bounds checks.
- C99 accepts packed structs and unions. Native C and Go calls pass small structs more efficiently.
- `make compiler-languages LANGUAGES=c99` builds a C-only compiler. `make compiler-host` prepares native providers.
- `ziran portable` selects and caches verified compilers by language, remembers mixed builds and checks image versions.
- Projects can select assembly, native, Windows, web and Android converters in `ziran.toml`.
- Assembly imports cover more x86-64, ARMv7, Thumb and AArch64 instructions, including NEON transfers and floating-point conversions.
- `zx2asm --arch` exports Linux assembly with hard-float and software floating point options for ARMv7 and Thumb-2.
- Linux NASM programs gain file mappings, shared frames, sockets, Wayland, renderer processes, Landlock and seccomp.
- The Linux runner handles TCP/IP, files and audio. Multiple windows can have separate tray icons and keep focus across Alt-Tab.
- X11 shows UTF-8 titles and recognizes keys through F35. Launchers can use each app’s own artwork or a theme icon.
- GTK 3 supports interactive controls, sortable models, editable trees and lists, keyboard selection and accessibility labels.
- Windows follows system motion, theme and refresh settings and keeps maximized windows stable while resizing.
- Windows adds text menus, CSS cursors and drag selection. Explorer launches display startup errors without a second console.
- Scrolling reuses rendered pixels and keeps wheel momentum within its original area. Large views recover omitted content.
- Text fields align with nearby labels. Checkboxes, radio buttons and rounded grid items keep their colors and edges.
- CSS adds named grid areas, individual transforms, animated shadows, balanced text and block alignment.
- CSS adds light-dark colors, OKLab and OKLCH gradients, blending, isolation and filters except `url()`.
- Nested media and feature queries preserve rule order. Imported stylesheets and shadow-tree content render with inherited styles.
- Images respect natural size, scale-down and rounded borders. Dotted and dashed borders fit each side.
- Text supports shadows, overlines, underline offsets and inherited decoration colors.
- `ziran/graphics/shader` validates WGSL and GLSL and submits vertex and fragment programs to the GPU provider.
- Linux Python adds child process descriptors, pipe redirection, path lookup and asynchronous process exits.
- Python improves async generators, loop management, socket coroutines, cancellation, task groups and traceback inspection.
- Python speeds up binary records, compression, text searches, large integers and code inspection, and fixes class and stream lookups.
- Python adds weak-set operations and explicit finalizers. ZX still retains referents.
- Go adds embedded resources, HTTP routing and Unix socket clients and servers, time zones, profiling and tracing.
- Go expands reflection, generic types, channels, maps, JSON streaming, file operations, child processes and Linux system calls.
- Java and Kotlin load Android and JDK declarations on demand. Kotlin can explicitly import Java source classes.
- Android adds Java callbacks, listener lambdas and asynchronous NDK frames. Tapping a web app no longer tints the whole page.
- TypeScript improves generic narrowing, inherited file methods and WebAuthn type checks.
- JavaScript fixes cross-window errors, global and method identity, console output, URL updates and dynamic import validation.
- Fetch bodies support streams and form data. Apps gain stream transforms, observers, scheduling, locks and URL patterns.
- IndexedDB, caches, cookies and private files last for the session. Restricted origins cannot read protected storage.
- Web pages can run WebAssembly, transform XML with XSLT, decode images and write JPEG and WebP from canvas.
- Linux adds Web Crypto and permission-controlled MIDI. WebGL restores state queries and adds extensions.
- Service workers can handle cached requests and messages. WebTransport supports HTTP/3 streams and datagrams on Linux.
- Media adds picture-in-picture events, WebM recording, Opus and VP8/VP9 codecs, audio worklets and live PulseAudio output.
- WebRTC handles data, audio and video with STUN. TURN relays remain unsupported.
- Apps can load permitted native SQLite extensions and connect directly to MariaDB and MySQL.
- Native builds fix false stack overflows in loops. GPU builds retain caller locations in arithmetic and stack errors.
