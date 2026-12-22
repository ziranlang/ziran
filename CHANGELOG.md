# Changelog

Short notes only. Older entries are in the git history.

## [Unreleased]

- Build a Windows app from three files with `zx2exe`: the DLLs it needs lie beside it, and it opens no console.
- A Linux button whose label takes several lines keeps the text color of its desktop theme, and pointer events tell the position inside the pressed element.
- Open windows from Python and Java programs with a `zx_view` function.
- Functions that run repeatedly are interpreted faster, and C images with simple `printf` calls are much smaller.
- Windows text uses the fonts a page names and follows the ClearType settings, and windows, text and icons have the right size at every display scale.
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
- Android apps check a function before its first call instead of all functions at the start, and use less memory.
- Android apps start their program while the window is prepared, and show the first picture sooner.
- Android paints each button once, which speeds up every page and fixes half-transparent buttons.
- Android draws round breathing clocks on the graphics chip and answers touches without waiting for autofill.
- Show lists and texts of any practical length; more than 512 children or buttons no longer ends the app.
- Draw only the visible part of tall borders, so typing in a long text takes a third of the time.
- Keep the style cache when a stylesheet uses :has(), so pages with it are restyled much less.
- Smooth GPU-drawn rounded edges over one pixel.
- Draw flat gauges and evenly rounded boxes on the GPU instead of making a bitmap for each size.
- Run native Lua code faster: JSON decoding takes a third of the time.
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

## [0.11.0] - 2026-12-13

- Compile an experimental subset of Java directly to ZX. Try [Petal Catch](https://ziran-lang.org/docs/libgdx) with the shared math and libGDX bindings. Running the game requires no JVM.
- Use Java array initializers, enhanced loops, switch expressions, numeric casts, text blocks and simple generic classes. The [Java guide](https://ziran-lang.org/docs/java) explains the supported forms of overloading, boxing, lambdas and class checks.
- Translate a saved ZX image into C with the standalone `zx2c` tool. Java, TypeScript, JavaScript, Lua and C programs share the ZX execution model.
- Explore separate [Java](https://ziran-lang.org/coverage/java) and [libGDX](https://ziran-lang.org/coverage/libgdx) reports. The [coverage page](https://ziran-lang.org/coverage) links to individual failures, identifies overlapping TypeScript checks and shows SDK and platform results.
- See multiple TypeScript errors in one run, including uninitialized fields, implicit parameter types and reads before assignment. Material controls expose consistent accessible names, and CSS scale factors accept percentages and reject lengths.
