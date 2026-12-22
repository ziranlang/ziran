# Changelog

Short notes only. Older entries are in the git history.

## [Unreleased]

<<<<<<< HEAD
- TypeScript: `Array.fromAsync(generator())`, `new Set(generator())` and other uses of generators as iterables compile and give the same result as Node.
=======
<<<<<<< open
<<<<<<< open
- The set operations of `Set`, `Map.groupBy` and `getOrInsert` are a C module, linked only when used. Rebuild older images that use `Map.groupBy`.
=======
=======
- `Boolean`, `Symbol` and `BigInt` prototype methods come from `ziran/javascript` instead of the runner.
>>>>>>> origin/master
- `new Date(2020, 1e100)` and other months far out of range give an invalid date again.
>>>>>>> master
- Windows apps can have an icon, a version and a publisher: `icon`, `version` and `publisher` under `[package]` in `ziran.toml`.
- `floor`, `ceil`, `trunc` and `sqrt` in C are single operations, about eight times faster in native programs.
- A web build stops when a page creates elements with `document` but uses something only the WebAssembly engine has, and names it.
>>>>>>> master
- An app built with an older Ziran says so and what to do, instead of `invalid builtin at byte N`.
- Web pages that use React DOM, `Promise` or `await` keep their document; classes may extend `Promise` there.
- An element can ask where layout placed it in its parent (`onLayout`); it is told after each layout. React Native's `onLayout` uses this.
- A program whose main body waits for something that can no longer happen ends with an error instead of waiting forever.
- Python: `asyncio.run`, `gather`, `create_task` and `wait_for` take promises of other languages, and can cancel them.
- Python dictionaries hash and compare keys in `ziran/python`; the engine only hashes text and counts writes to a table. Rebuild older images.
- Pictures with large empty borders draw only their visible part, which saves phones most of the work.
- `Date` and `Temporal` are C modules, linked only when used, and give the same results in the runner, native programs and browsers. `toString()` of a date is about 90 times faster; creating and changing dates is slower for now.
- `structuredClone` copies dates.
- A solid page background costs the GPU nothing; it is what the picture is cleared to.
- Android: when the GPU is slower than the display, a tap shows in the next picture instead of behind older ones.
- `<b>` and `<strong>` are bold in apps, as in browsers.
- Programs without a window that use React Native link as native programs again.
- An animated picture with a percentage height no longer lays out the whole page for each new picture.
- A program links one copy of `ziran/host`, also when it is linked from outside the SDK.
- A control placed directly in a window takes its own row, like any other block.
- C modules such as gdx, terminal, text and zip give importers their exact TypeScript types; their classes need `new`.
- Android: pages with large pictures and carousels draw faster; hidden neighbors and square clips cost no shader work.
- `asyncio` in Python has tasks, `gather`, `wait_for`, `timeout`, `TaskGroup`, `Lock`, `Event` and `Queue`; async programs run again after the promise change.
- Web apps with their own engine can compile their busiest functions; `tools/compiled-functions.py` records which.
- `ziran-run --call` and stored data write numbers as `42` instead of `4.2e1`.
- Python's `except TypeError` and `except ValueError` catch errors of C modules and the runner.
- Linux: a program that exits or fails while its window opens no longer crashes, and saves first.
- Programs that read a line ask for it in a dialog on a web page, and a console program shows there why it stopped.
- Every language can use LÖVE and other Lua libraries: they read, set and loop over Lua tables.
- Lua programs load their own files by name again, and library calls and loops are several times faster.
- Insets of an element in an open dialog count from the dialog, not from the page.
- JSON in the browser is many times faster, and long texts no longer block a page.
- Browser views decode every picture and 3D texture format once, handle right-click, both wheel directions and Escape, and keep chosen frame handlers running in hidden tabs.
- `bounds()` and the pointer find a sticky element where it's drawn when the whole window scrolls.
- Promises, `Array.fromAsync` and disposable stacks are C modules of `ziran/javascript`, linked only into programs that use them.
- Fixed rare crashes when memory was cleaned up during `finally`, scroll handlers, HTML streams or entering fullscreen.
- Python (early): not fully tested yet; some operations still give wrong results, and large dictionaries are slow; see the [known issues](docs/known-issues.md).
- Packages share the files they hold of each other: one identity and one state per file in every image.
- A type table made by a newer version is refused with an error that says so.
- C programs: `zxv_types` is gone; public types are now part of the image.
- Known issues: [docs/known-issues.md](docs/known-issues.md).
- Draw Android pages at their new size when the keyboard opens or closes on Android 15.
- Programs without a window now wait for timers, and a failed async main ends with an error status.
- The return value of a C program's `main` is its exit status.
- TypeScript: call Map, Set and WeakMap methods on values with several types, such as `(c ? a : b).set(k, v)`.
- `WeakMap` no longer gets slower with many short-lived keys.
- Python dictionaries and sets no longer get slower with every entry they hold.
- Python integer arithmetic, comparisons, `len` and list indexes run several times faster, and index errors read as in CPython.
- Python: `asyncio.run` works inside functions, `await` in every expression, and `asyncio.sleep` exists.
- Python raises an error where it silently calculated by JavaScript's rules.
- Python has the set and Counter operators, `IntEnum`, the common list, tuple, range and set methods, and nearly all of `math`.
- Python has the usual methods of `str`, `bytes`, `int` and `float`, `%` formatting, `str.format` and full format specs.
- Python dates, paths and namedtuples work as dictionary keys. Dates compare across time zones.
- Counter, defaultdict, OrderedDict and lru_cache stay fast with many keys.
- `except Exception` in Python catches errors thrown by packages.
- Pass Python floats as plain numbers to every function, method and callback of a package.
- Build a Windows app from three files with `zx2exe`: the DLLs it needs lie beside it, it opens no console, and its errors go to a file. `ziran run` opens windows on Windows too.
- Text without a color is black on a white page, as in browsers. It is white on dark only where the page declares `color-scheme: dark`. Buttons and fields without colors match it, and controls drawn by the desktop keep the text color of its theme.
- Pointer events tell the position inside the pressed element.
- Open windows from Python and Java programs with a `zx_view` function.
- Functions that run repeatedly are interpreted faster, and C images with simple `printf` calls are much smaller.
- Windows text uses the fonts a page names or brings along in `@font-face`, with their kerning and ligatures, and follows the ClearType settings, and windows, text and icons have the right size at every display scale.
- React Native animations with `useNativeDriver` keep moving while the program is busy, on Linux, Windows and Android.
- Frame callbacks can return `transform` and `opacity` to move or fade an element without layout.
- Stack positioned siblings in tree and `z-index` order, for painting and for pointer input.
- Size items of a flex column to their contents unless they stretch, and honor `align-self: flex-start`.
- Show a focus ring after a dialog opens or closes only if the focus before it had one.
- Add `performance.now()` to compiled apps and Android; it was undefined there.
- Type faster in long desktop texts.
- A minimized Linux window keeps running but draws nothing until it is shown again.
- Paint an unchanged desktop button or field once instead of for every picture on Linux.
- Let a window sleep until a stored document changes, and wake it once per change on Linux.
- Android apps check a function before its first call instead of all functions at the start.
- Android apps start their program while the window is prepared, and show the first picture sooner.
- Android paints each button once, which speeds up every page and fixes half-transparent buttons.
- Android draws round breathing clocks on the graphics chip and answers touches without waiting for autofill.
- Show lists and texts of any practical length; more than 512 children or buttons no longer ends the app.
- Draw only the visible part of tall borders, so typing in a long text takes a third of the time.
- Keep the style cache when a stylesheet uses :has(), so pages with it are restyled much less.
- Smooth GPU-drawn rounded edges over one pixel.
- Draw flat gauges and evenly rounded boxes on the GPU instead of making a bitmap for each size.
- A program that reads or writes outside its memory ends with `trap: memory access out of range`.
- Run native Lua code faster: JSON decoding takes a third of the time.
- Scripts in compiled HTML pages run in the browser again.
- Web builds started at the same time no longer pick up a half-written image reader.
- Web builds need Emscripten only for programs that use the full engine or C modules.
- `npm run bindings` stops when a regenerated declaration loses a name or becomes less precise.
- Run Lua programs on web pages again: pages and editor previews pick the engine from what a program uses.
- Read a linked package's Android service through relative and symlinked links.
- Name the missing resource when an Android image is drawn before it is registered.
- Give windowless programs their scalar data store in `ziran run` and `ziran package`.

- Lua coroutines work in web builds again.
- Modules in other languages receive Lua strings as text, and bytes that are not text stay unchanged.
- Compile Lua into standalone ZX and native programs, with faster numeric code and table access.
- Run Lua programs from any project without naming `ziran/host` in its manifest.
- Move Lua, Reflect, Proxy and JSON out of the engine into modules that programs link only when they use them.
- Builds no longer drop to one worker because of reclaimable file cache.
- Build Android apps ahead of time for all ABIs at once, reusing unchanged native code.
- Android scrolling keeps sub-pixel motion, and text fields support system autofill.
- Correcting text in the middle of an editor keeps the cursor in place.
- Android 9 plays every sound instead of only the first one.
- Buttons and screen readers on web pages follow updates that waited for the network.
- Match more of React DOM's server, static, test and JSX entries.
- Match React Native's animation, gesture, press and platform rules, checked against React Native itself.
- Timers fire in native windows, and `useWindowDimensions` works in the first render.
- Improve TypeScript overloads, generics, regular expressions and class checks.
- Add Python `cmath`, half-precision floats and more `print()` options.
- Scalar math gives the same results on every platform through one portable library.
- Build published packages in parallel.
- Run function calls and C modules in web builds faster.

## [0.11.0] - 2026-12-13

- Compile an experimental subset of Java directly to ZX. Try [Petal Catch](https://ziran-lang.org/docs/libgdx) with the shared math and libGDX bindings. Running the game requires no JVM.
- Use Java array initializers, enhanced loops, switch expressions, numeric casts, text blocks and simple generic classes. The [Java guide](https://ziran-lang.org/docs/java) explains the supported forms of overloading, boxing, lambdas and class checks.
- Translate a saved ZX image into C with the standalone `zx2c` tool. Java, TypeScript, JavaScript, Lua and C programs share the ZX execution model.
- Explore separate [Java](https://ziran-lang.org/coverage/java) and [libGDX](https://ziran-lang.org/coverage/libgdx) reports. The [coverage page](https://ziran-lang.org/coverage) links to individual failures, identifies overlapping TypeScript checks and shows SDK and platform results.
- See multiple TypeScript errors in one run, including uninitialized fields, implicit parameter types and reads before assignment. Material controls expose consistent accessible names, and CSS scale factors accept percentages and reject lengths.
