# Changelog

Short notes only. Older entries are in the git history.

## [Unreleased]

- Functions made inside loops are about five times faster in native programs, and loops that change variables around them or at the top level two to six times.
- A web page whose program prints text loads about 24 KB less: its scripts leave out the file system and what only windows need.
- With `ziran/mui`, buttons and fields stay readable on Linux if the app is dark and the desktop light, or the reverse: GTK draws them in the look that the page's `color-scheme` names.
- `box-shadow` takes `inset`: the shadow is drawn over the background, inside the border and its round corners.
- A larger `box-shadow` around a square box keeps square corners, and one around an almost square box almost square ones, as in browsers.
- Making small objects and short arrays in TypeScript takes about half the time in native programs.
- Before Android 12, apps without a theme of their own show their icon while they start, on a light or dark background as the phone is set. Before, the window was empty.
- Web programs that open other apps can run apps that wait for something. The coverage suites use an engine with patterns and waiting for all their programs.
- Font sizes keep their fraction, as in browsers: 13.33 px or `0.9em` are no longer rounded to whole pixels. On Linux, letters take the desktop's smoothing and hinting, as GTK's do.
- Loops up to the `length` of a typed array are about ten times faster in native programs, and twenty to thirty times in the browser.
- Records of the same shape share their field names, so apps need less memory for their data: a record with two fields takes 104 bytes instead of 136.
- Console programs on the web run in the C engine too, which translates them while they run: number and text work is several times faster, the page loads about 250 KB more. Only programs that use `document` stay in the browser runner.
- In native programs `map`, `filter`, `sort`, `forEach` and the like are up to six times as fast with small functions: sorting texts takes 0.2 µs per item instead of 0.8.
- Sorting or comparing by a `string | null` field no longer ends in a TypeError.
- Chrome before version 115 translates running programs too, as long as nothing holds up the page.
- Programs in the browser turn their busy functions and loops into WebAssembly while they run, a little between pictures, and so do `.zx` files opened in the web runner.
- `Number(text)` with plain digits takes a quarter of the time in native programs, and `slice`, `substring`, `<` between texts and `String(number)` a third less.
- `window.Error` and the other error classes are the real ones, also in workers.
- Scripts inside a document (`<script>`, frames, `importScripts`) work again when they need more of JavaScript than a single file, such as `count++` or classes; they stopped with "invalid web script".
- Programs without a window that use `document` run again in `ziran run`; they stopped with "property access requires an object".
- An error in an async function that nobody catches no longer disappears: a program without a window prints it with its trace and ends with code 1, as in Node; an app reports it, on Android in the log, and keeps running. Python names tasks whose error was never retrieved when `asyncio.run` ends.
- A comparison such as `v > 3` in a native loop gives the right answer again when `v` comes from a function that writes something and gives numbers and other values.
- Building a text letter by letter is six times faster in native programs: 100,000 letters take 0.8 ms instead of 5.
- With `ziran/mui` on a Linux desktop, the GTK theme now also draws switches, sliders, progress bars and red buttons, and text in buttons and fields has the desktop's size.
- Loops over arrays run faster in native programs, and add 30 % less code: the sum of a list takes a quarter less time.
- An SVG shape such as `<text>` outside an `<svg>` gives a warning with its place and shows nothing, instead of ending the app.
- `ziran/mui/platform.css` is gone: apps remove its import. Each style file holds its own platform rules, and their order no longer matters.
- Small Python apps are far smaller: a window with a counter is 52 KB instead of 370, close to TypeScript, one with a list 45 KB instead of 708 and a to-do list 95 KB. A program brings only the operators, methods and dictionary code that it uses.
- Python functions made in a comprehension all see its last item, as in CPython.
- An exception in a handler of a Python window shows its type, message and function, on Linux and in the browser, and `sys.exit()` in one ends the program. A program in any language can describe its own errors this way.
- TypeScript classes keep their methods once on the prototype, which the image names by kind: making 300,000 objects in a method takes 70 ms instead of 135.
- A stopped animation with `useNativeDriver` no longer jumps by a pixel now and then when the program draws again.
- A native loop that counts in the number fields of a record runs four times as fast, and `a < (b >> (c))` is read as a comparison.
- Window pages load about 110 KB less JavaScript: the TypeScript runner and the image reader stay out of pages the WebAssembly engine runs.
- React Native apps draw only the component that changed: one row in a list of 75 takes a quarter of the work, and a screen opens in half.
- The window keeps the parts of a React screen that did not change, with their styles and layout, also around a part that did.
- Android selects text with `user-select`: a long press takes the word, handles change the ends, and the menu copies, shares or selects all.
- Screen readers on Android skip rows a list hides.
- Turning the wheel fast calls `onScroll` and draws once per frame on Linux and Windows, no longer once per step.
- Native TypeScript adds to arrays with `push` and takes from them with `pop` without a call: 100,000 numbers take 0.2 ms instead of 3.
- Scrolling a page with still 3D figures no longer draws them anew for every picture.
- An app brings the shared objects of plain values, such as `Array.prototype`, itself, and only those its code can ask for. A change to any runner header rebuilds the runner.
- Native TypeScript calls methods, constructors and passed functions in loops without the runtime, and functions on numbers count in integers: a million method calls take 2 ms instead of 37, a hash over 20 million numbers as long as in C.
- Web pages of programs that use no patterns load an engine without PCRE2, about 80 KB less to download.
- Programs with many pictures need far less memory on Linux. A picture is kept once, on the graphics chip, near the size it is shown at, and only close to the visible part. Photos takes 150 MiB after scrolling through 5,000 pictures instead of 277.
- Android does the same, and decodes pictures beside the program: a 12-megapixel photo opens without stopping it, stays visible while a sharper one is decoded for zooming, and comes back after a lost graphics context.
- So do web pages: looking at four 12-megapixel photos takes 63 MiB of program memory instead of 197. A page whose graphics context the browser takes away is drawn again instead of stopping.
- Native TypeScript reads letters (`s[i]`, `charCodeAt`, `charAt`, `at`) 5 to 8 times as fast and template texts 6 times, and programs that make many short values spend far less time collecting memory.
- A web page whose Content-Security-Policy forbids WebAssembly says so in the page, with the rule to add, instead of staying empty.
- Scrolling a page with a sticky header keeps every button, slider and label as it was. Before, boxes lost their color or turned black.
- `assetReady(path)` from `ziran/assets` reads a large app file beside the program and tells when `asset(path)` answers at once.
- TypeScript takes a list where a type asks for some of its methods, such as `{ map(...) }`.
- The first picture on Linux and web pages measures text in the fonts its CSS names, so nothing jumps at the first click. A web font that arrives late lays the page out once more.
- Recursion goes 4,000 calls deep instead of 512, also on Windows and Android and in async functions. Endless recursion is a RangeError on every device.
- Native TypeScript and JavaScript run loops over arrays, records and numbers without calling the runtime until something unusual comes: a matrix product takes 2 ms instead of 6. Programs with an inner `for…of` after a loop that never runs no longer stop the compiler forever.
- Text keeps a color that lets the page show through, such as `rgba(0, 0, 0, 0.6)`, and so does everything that uses `currentcolor`. Before, the color was ignored and Material UI pages were too dark.
- A `box-shadow` without a color takes the color of the text.
- On Linux the mouse selects text with `user-select: text`: words, paragraphs, across elements, copied as written with Ctrl+C. Browsers follow.
- On Linux a pasted text no longer waits for the next key or mouse movement now and then.
- The browser runner accepts images that name the parents of plain values. Its values keep the browser's own, which get the keys they lack.
- Lists glide on after a swipe on Android and on web pages with a touch screen, as far as in React Native, and a touch holds them. They also scroll from rows that react to a press, and quick swipes are no longer lost or taken for a press.
- On Android 12 and later, lists stretch at their ends instead of glowing, as in other apps.
- On Android, lists show a thin bar while they move, as in React Native. `scrollbar-width: none` hides it.
- Android's screen reader can scroll lists. Paging and animated scrolling follow the phone's animation speed.
- On Android, what an app prints, warns and fails with is in the device log: `adb logcat -s Ziran`.
- On Android before 12, lists show light at an end that is pulled or run into, by `overScrollMode`.
- Paging, snapping, `decelerationRate`, locked and nested lists move as in React Native on Android, and tell of it in the same order.
- Windows on web pages have `requestAnimationFrame` and `cancelAnimationFrame`, and `performance.now()` works there without a timer beside it.
- Pages drawn with WebGL no longer wait for the graphics process after each picture and upload, which took 6 to 8 % of a React page's time.
- Native programs run number loops and typed arrays much faster, also in functions that use objects: a sieve over a `Uint8Array` takes 30 ms instead of 186.
- Pages in the browser runner make functions up to 20 times faster and objects with methods 7 times: 300,000 closures took 9.5 s and take 0.45 s.
- On Linux with Clang, `ziran run` compiles the busiest functions of a program after a second of computing, a few at a time, and starts with them the next time. Shovey's hint test takes 14 s the first time and 9 s after that, instead of 160 s. `ZIRAN_HOT_CODE=0` turns it off.
- Lua games and other programs that fill tables take about a quarter less time as native programs: appending to an array and reading an empty slot no longer leave the direct path.
- Borders and outlines can be half transparent, and text fields fill their column. React Native's fields draw no fill or frame of their own.
- Android's start picture stays until an app or game shows its first real one (tested on Android 9, 12 and 15).
- Android answers a touch without waiting for the next display period, and pages with large pictures come back sooner: the pictures stay on the graphics chip, up to the size of two windows.
- Soft shadows are drawn up to 3.6 times faster and borders 1.5 times on phones without a division instruction, with the same pixels.
- Pages with 3D scenes open at once on Android: large textures are decoded beside the program, and those out of view go when memory is low.
- A focus ring appears after a key, not when a page moves the focus after a click or a touch.
- Building a text piece by piece, as in `text += part`, takes time in proportion to its length: 100,000 pieces take 6 ms instead of 181 ms.
- Built-in functions such as `[].slice` or `String.fromCharCode` can be read as values in TypeScript, with TypeScript's own types.
- Deleting a field of an object with 16 or more no longer stops programs in the Wasm engine, as in windows on web pages, or finds the removed field.
- The desktop module loads file icons and thumbnails at the display's size.
- Emoji keep their colors in Linux and Windows windows and on web canvases, and a font list that names an emoji font draws its letters in its first font.
- React Native apps run on Windows, with `Platform.OS` "windows", and network modules find curl there.
- Windows on Linux follow the scale of the display, from the desktop's settings, `GDK_SCALE` or `Xft.dpi`: sharp at every size, with the same layout, also when it changes. Clipped edges stay sharp at 125 and 150 % on every system.
- Android shows as many images of a provider as the scene has, not at most seven.
- SQLite on Android has the JSON and mathematical functions that it has on Linux and Windows.
- Screen readers on Android and in browsers get `aria-description` and `aria-busy`.
- `autocapitalize`, `autocorrect`, `enterkeyhint` and every `inputmode` reach the keyboard on Android and in browsers.
- A control without an `id` keeps its focus, text and choice when others appear or go above it.
- Python programs contain only the support code they can use: `examples/hello-window/main.py` shrinks from 355 KB to 7 KB.
- Native programs without text patterns are smaller: 400 KB on Linux and Windows, 265 KB in the Android library.
- Marked is the module `ziran/marked` (was `ziran/text/marked`), and its public rules match in every program.
- Terminals and other boxes around a focused field scroll with far less work, and new contents appear at their scroll position at once.
- Loops and recursive functions over numbers in TypeScript run 2 to 15 times faster as native programs.
- `Math.floor`, `Math.max`, `Math.imul` and nine others are plain arithmetic: up to 100 times faster as native programs. Images that need no other part of `Math` are up to 155 KB smaller.
- `RegExp` is a module with the same results on every target, linked only where a program uses it. Searches with a pattern in the source are up to 20 times faster. Apps with patterns must be built again.
- The compiler cache is cleaned while builds run, so it no longer grows without limit on a busy computer.
- `JSON.parse` and `JSON.stringify` of ordinary data are 2 to 40 times faster in native programs, as fast as in 0.11.0 or faster.
- `const [a, b] = value` takes about half the time when the type of `value` is unknown.
- LÖVE games run in browsers from TypeScript, JavaScript, Python, C and Java as they do from Lua.
- Functions, classes, methods and getters have the same `name` as in JavaScript, also in TypeScript and under computed keys.
- `const [first, ...rest] = list` is fast for long lists.
- Spread arguments work in every built-in call that TypeScript accepts, such as `new Date(...parts)`.
- Class fields without a type, such as `items = new Set([1, 2])`, get the type TypeScript gives them; an empty `new Map()` holds anything.
- A page opens faster the first time: rules that cannot apply to an element are left out early.
- An app can have pages built at rest, before their first visit: `onFrame` returns `prepare` next to `nextFrame`. A touch ends the work.
- A moving picture in a box of a fixed size is painted without a new layout, also when its size is in percent.
- A method that uses `this` works when it is called through an interface, an object type or a ref.
- Building an Android app again after a small change takes a quarter of the time: unchanged Java and generated code are found at once, and the linker optimizes only what changed.
### Language rules leave the runner
- Operators on other values than numbers and text call a function that the image names; rebuild older images.
- C functions called directly, through pointers or by `qsort` run four to five times faster in native code.
- JavaScript's `Object.prototype`, `Function.prototype`, `Boolean`, `Symbol`, `BigInt`, number, string, array and typed array methods, `Intl`, `Date`, `Temporal`, promises, maps and sets, `Reflect`, `Proxy` and JSON are C modules of `ziran/javascript`, kept only where a program can reach them. Python and Java images carry none of them.
- Lua and Python dictionaries moved to their own modules; the runner keeps only neutral builtins. Rebuild older images; an image from an older Ziran says so.
- A program whose main body waits for something that can never happen ends with an error.
- An app whose saved data another process holds opens and waits for it instead of ending after three seconds.
- Windowless programs wait for timers and get their data store; a failed async main ends with an error status.
- Most string methods run two to five times faster, and array methods such as `splice`, `slice`, `push` and `shift` five times and more.
- Repeated functions interpret faster; `WeakMap`, Python dictionaries, sets and Counter stay fast with many keys; `Date` `toString()` is about 90 times faster.
- Scalar math gives the same results on every platform. Out-of-memory accesses end with `trap: memory access out of range`.

### TypeScript and JavaScript
- `const [a, b] = value` takes any iterable; `Array.fromAsync`, `new Set` and others take generators.
- Map, Set and WeakMap methods work on values of several types; better overloads, generics, regular expressions and class checks.
- `new Date(2020, 1e100)` gives an invalid date again; `structuredClone` copies dates; `performance.now()` exists everywhere.

### Python, Java, Lua and C
- Python: `asyncio` (tasks, `gather`, `wait_for`, `TaskGroup`, locks, queues) works with promises of other languages; `except TypeError`/`ValueError`/`Exception` catch errors of modules and the runner.
- Python has most `str`, `bytes`, `int`, `float`, list, set, Counter and `math` methods, `cmath`, `IntEnum` and full formatting; integer code is several times faster. Python is early: see the [known issues](docs/known-issues.md).
- Java and Python open windows with `zx_view`.
- Python raises an error where it calculated by JavaScript's rules; dates, paths and namedtuples work as dictionary keys; floats pass to packages as plain numbers.
- Lua calls methods of byte views with a colon, `bytes:subarray(1)`, as it does for lists; with a dot the error says so.
- Every language can use LÖVE and other Lua libraries; Lua compiles to standalone ZX and native programs, runs faster and loads its own files by name.
- C: `floor`, `ceil`, `trunc` and `sqrt` are single operations; `main`'s return value is the exit status; small `printf` images are much smaller; modules give exact TypeScript types.

### Layout and drawing
- `style` takes an object in every window; text elements can stand directly in a `<window>`; `<b>` and `<strong>` are bold.
- Grid lines can count back from the end, as in `grid-column: 1 / -1`.
- Long words stay whole and flex rows and grids make room, as in browsers; `overflow-wrap` and `word-break` split them.
- Borders push contents inward in every window, as in browsers, so bordered buttons, fields and boxes of automatic size grow by their border; `transparent` borders are invisible.
- Rows stretch their children to one height by default, and automatic margins share the free space of rows and columns, as in browsers and React Native.
- Wrapped lines share the free height unless `align-content` says otherwise, `wrap-reverse` starts at the bottom, and `aspect-ratio` works on every box, as in browsers. Centered content rounds half pixels up.
- Text fields have `onFocus`, and `onFocus` and `onBlur` tell the text of the field.
- `scrollTo(element, x, y)` in `ziran/scroll` moves contents to a place on both axes, also from an effect whose contents are new.
- `contain: size` ignores a picture's own size; a picture of unknown size takes no room.
- Text beside an element in a flex row, column or grid is drawn in every window, as an item of its own, and `{() => null}` draws nothing.
- `font: inherit`, `em` and percentages follow the font of any ancestor in windows, `<p>` takes the font size around it, and `line-height: 150%` is inherited as a height.
- Focus rings and other outlines keep whole display pixels and their distance from the box at 125, 150 and 175 %.
- Lists, fields and buttons with `appearance: auto` keep their own background and border in the browser.
- Boxes that are as wide as their line, such as a label with a check box, keep it on one line, and a button draws its text beside an icon.
- `<select multiple>` and `<select size>` are list boxes in every window; they used to end the program.
- Buttons in native windows follow `text-transform`: Material labels are uppercase, as in the browser; in the look of a Linux desktop they keep their case.
- Windows without an HTML document run timers in `ziran run`, and native programs may call `performance.now()`.
- `onLayout` and `bounds(id)` tell an element's place, border, scroll and size; sticky elements and dialog insets are found where drawn.
- Text without a color is black on white unless the page declares `color-scheme: dark`.
- Flex columns size items to their contents; positioned siblings stack in tree and `z-index` order.
- Frame callbacks can return `transform` and `opacity`; React Native animations with `useNativeDriver` keep moving while the program is busy.
- Linux keeps icons and buttons on the GPU, paints unchanged controls once, and sleeps minimized or idle windows.
- GPU drawing of solid backgrounds, rounded edges, gauges and tall borders is cheaper; large empty picture borders are skipped.
- A box next to a changing part of the window no longer loses a row of pixels.
- Lists of any practical length, faster typing and cursor-stable corrections in long texts, the style cache kept with `:has()`, and focus rings only where focus had one.
- Pointer events tell the position inside the pressed element; buttons and screen readers follow updates that waited for the network.

### Platforms
- Windows: `zx2exe` builds an app with its DLLs, an icon, version and publisher; a second build compiles only what changed; text uses the page's fonts and ClearType at every scale.
- Android: faster pages with large pictures and carousels, earlier first picture, sub-pixel scrolling, autofill, keyboard resizing on Android 15, and every sound on Android 9.
- Web: Lua runs again with coroutines; pages pick the right engine; JSON is much faster; React DOM, `Promise` and `await` keep their document; programs that read a line ask in a dialog.
- Browser views decode every picture format once and handle right-click, both wheel directions and Escape.
- Web builds need Emscripten only for the full engine or C modules, stop with a named reason when a document page needs the full engine, run compiled page scripts again, and may compile their busiest functions.
- Tapping an Android reminder opens the app and tells it which target the reminder named.
- Android checks a function before its first call, paints each button once, draws round clocks on the GPU, and names a missing resource; a linked package's Android service is found through links.
- Linux: a program that exits while its window opens no longer crashes.
- Terminal and other programs that draw in a C component start again; windowless React Native programs link again.

### Tools and packages
- A build starts again when a source file changed while it was compiled; packaging stops with a message.
- Importing the finished image of `ziran/react/native` works again.
- A program links one copy of each shared package file; published packages build in parallel.
- Builds keep all workers; Android builds every ABI at once and reuses unchanged native code.
- `ziran-run --call` and stored data write `42`, not `4.2e1`.
- Public types are part of the image (`zxv_types` is gone); a type table from a newer version is refused; packages share one identity and state per file.
- `npm run bindings` stops when a declaration loses a name or precision.
- React DOM and React Native entries, animations, gestures and timers match their references more closely; the accessibility example's ARIA states follow its state.
- Fixed rare crashes during `finally`, scroll handlers, HTML streams, disabled fieldset construction, fullscreen and window exit.

## [0.11.0] - 2026-12-13

- Compile an experimental subset of Java directly to ZX. Try [Petal Catch](https://ziran-lang.org/docs/libgdx) with the shared math and libGDX bindings. Running the game requires no JVM.
- Use Java array initializers, enhanced loops, switch expressions, numeric casts, text blocks and simple generic classes. The [Java guide](https://ziran-lang.org/docs/java) explains the supported forms of overloading, boxing, lambdas and class checks.
- Translate a saved ZX image into C with the standalone `zx2c` tool. Java, TypeScript, JavaScript, Lua and C programs share the ZX execution model.
- Explore separate [Java](https://ziran-lang.org/coverage/java) and [libGDX](https://ziran-lang.org/coverage/libgdx) reports. The [coverage page](https://ziran-lang.org/coverage) links to individual failures, identifies overlapping TypeScript checks and shows SDK and platform results.
- See multiple TypeScript errors in one run, including uninitialized fields, implicit parameter types and reads before assignment. Material controls expose consistent accessible names, and CSS scale factors accept percentages and reject lengths.
