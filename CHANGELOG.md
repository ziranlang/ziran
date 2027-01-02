# Changelog

## [Unreleased]

- ZX supports reentrant POSIX time conversions and reports overflow for out-of-range timestamps.

- Language coverage includes Rust and counts Kotlin and Pascal Script standard libraries alongside syntax.

- ZX pthreads honor requested stack sizes and report live stack bounds and guard sizes.
- ZX now aligns heap allocations and stack frames to 16 bytes, fixing Rust HashMap assertions.
- Large binary tables in C and assembly programs occupy less space in ZX images.
- `performance.measure()` uses the same clock as `performance.now()` for document events, so rounding cannot put a completed event in the future.
- JavaScript and TypeScript browser coverage slows during interactive work and resumes idle workers as capacity returns.
- The headless Linux runner skips mapping small images, touches less stack memory at startup and runs loops with repeated calls and standard input faster. `performance` and timers stay available in functions that run often.
- TypeScript checks deferred imports, computed module names, JSDoc imports, classes destructured from CommonJS exports and self-referencing JavaScript variables. Checks respect leading `@ts-nocheck` directives. What a callback without parameter types returns decides the type of its call.
- Java programs have all of `java.io`, `java.nio.file`, `java.nio.charset`, `java.util.zip` and `java.util.jar`, and the buffers of `java.nio`. Own classes can extend `AbstractMap` and implement `Map` or `Collection`, and libGDX takes the streams and files of a program. `Formatter` and `String.format` follow the JDK in all formats but dates. Java programs start faster and their images are smaller, because files share their helpers and unused classes stay out. Loops over numbers, `StringBuilder` and `Math` run many times faster. Programs that create many libGDX objects run up to three times faster.
- On 32-bit phones, large histories use less temporary memory. Android can reclaim unused pages as the app runs.
- Rounded buttons and cards with matching corners draw faster, especially on 32-bit ARM Android phones.
- Packaged C programs spend less time in calls of native functions and of function pointers, for example with a database.
- On Linux, starting an app again shows its open window, and a newer build takes over that window with its state. `severalWindows` keeps windows apart. `ziran run` shows the name and icon of the app.
- `ziran/text/glob` matches paths against patterns such as `src/**/*.{c,h}`, and `ziran/process/seccomp` builds Linux system call filters from rules.
- `ziran/terminal/tui` draws text interfaces and reads keys, pasted text and the mouse, and `ziran/process/console` connects them to the terminal a program runs in. See `examples/terminal-list`.
- `ziran/process/folders` lists whole folders within limits, copies them and resolves paths whose last parts are missing.
- `ziran/ip/socks5` reads and writes SOCKS5 messages, for programs that use a proxy or are one.
- Coverage tests and API inventories are an optional download in `tests/coverage`.
- `ziran modules install` fetches just the toolchain modules and your selection. `ziran modules update` gets every module’s latest source.
- React Native's texts, fields and dialogs on Android have the same line breaks, line heights, font sizes and room around the letters as in the original. Some lines are a little higher or lower than before, so look at tight layouts once.
- On phones, cards and buttons with a border no longer show a faint line across their fill.
- Builds for Linux, Windows, Android and the web keep compiled parts in the `build/` folder of each module, and only the newest version.
- `ziran run` keeps a program's machine code beside it in `build/`, in one file that a changed program replaces.
- Ziran no longer fills `~/.cache/ziran`. `ziran install` also removes what older versions left there and no longer use.
- Type checks show where to reinstall missing declarations.

## [0.14.2] - 2026-12-31

This release fixes TypeScript programs that stopped with “expected a constructor”, for example with Three.js lights. Native Lua programs are almost half the size again.

### All changes

- `new` works again in TypeScript on a function expression without a name, such as `new THREE.DirectionalLight()`. 0.14.0 and 0.14.1 stopped with “expected a constructor”.
- Native Lua programs are almost half the size again. Only programs that can look at Lua's local variables need the larger code.
- Scripts of web workers and audio processors can use the methods of typed arrays, maps and sets that they receive in messages. Errors, dates, patterns and big integers keep their kind.
- `ziran --version` prints the version, on Linux and Windows.
- `ziran/http` offers `parseEvents` and its types to TypeScript.
- An app keeps one copy of each installed package, in its `modules/` folder. Run `ziran install` once after the update. Old copies in the cache are removed.
