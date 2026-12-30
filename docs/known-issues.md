# Known issues in 0.12.0

Fixes for these are finished and follow in 0.12.1, except where a line says otherwise.

## Web

- React DOM pages stop in the browser with "value is not callable". Pages that draw through `<window>` work.
- A page whose root element is not `<window>` stops.
- Pictures loaded through ziran/graphics stop a web page, `scrollBy` does nothing, and a small page reserves about 530 MiB of memory.
- LÖVE games on the web stop with "Asyncify is not defined" when they load images, save files, open dialogs or use the clipboard.
- In the browser, Proxy handlers are 14 to 32 times slower than in 0.11.0, and `Math.random` about five times.

## User interface

- A button, input or switch placed directly in `<window>` stops the app with "window text must be inside an element".
- More than 512 children of one element, clickable areas or pictures end an app.
- On Linux, an app that stops with an error while its window is opening can crash or hang after printing the error.
- On Linux computers without a graphics chip, apps need noticeably more CPU to draw than in 0.11.0, for example when scrolling.
- React Native views are laid out in whole dp, where React Native rounds to pixels of the screen. On a screen with a density of 2.75, an edge can be up to half a dp off.
- Outside HTML pages, text can be selected only where `user-select` allows it. HTML pages allow it everywhere, as browsers do. It works with the mouse on Linux and Windows; right-to-left text gets a wrong highlight.
- On Android 5 and 6, plural forms, lists, relative times, compact numbers and units are in English, because these versions have no locale data for apps. The [JavaScript library](../modules/javascript/README.md#intl-and-locale-methods) lists the limits of each version. These limits stay.
- In an inverted list the mouse wheel moves the rows the way they are seen. In React Native on Android the wheel goes the other way.

## TypeScript and packages

- Types in a published package's declarations lose detail: `T | undefined` reads back as `T | void`; conditional and mapped types, index signatures such as `Record<string, X>` and generics with defaults appear as `any`; optional and rest tuple members are lost.
- `a!` after an assignment of `X | undefined` is refused with TS2532.
- The sign of a NaN can differ from Node and between devices. Only a program that reads the bytes of a `Float64Array` can see it. No fix is planned.
- `(x as any).f?.()` and `(x as any)?.f()` stop with "property access requires an object".
- Building a long text piece by piece gets slower as the text grows: 100,000 letters take about 0.2 seconds.
- Python's standard library, numpy and JSON always come from the installed Ziran version, even if ziran.lock names another.
- C: errno and the rounding mode set with fesetround don't carry over into the files of another installed package.
- In the browser, JSON is several times slower than in 0.11.0.
- If a build is killed, a file named like `app.zx.XXXX` can stay next to the output. It can be deleted.

## Lua

- Lua is much slower than in 0.11.0, above all in the browser: `pairs` is about 24 times slower natively, and tail calls about ten times (roughly 0.9 instead of 0.1 microseconds each).
- `pairs` and `next` fail on records and lists from other languages. Before passing a table to a function of another language that has no declared type for it, convert it with `table.torecord` or `table.array`.
- LÖVE's `mapPixel` and `performAtomic` callbacks lose their results.
- load, loadstring, loadfile, dofile and string.dump are missing. love.filesystem.load and love.thread.newThread cannot load Lua files or text either.
- newproxy, debug hooks and weak tables (`__mode`) aren't available.
- TypeScript and JavaScript programs cannot use a package written in Lua from its compiled image. Import its Lua source instead.
- C programs cannot read or write Lua tables.
- LÖVE from TypeScript and Python: 195 of 334 functions can be imported. The others work only in Lua.
- Errors raised by LÖVE functions name a line in lua.c instead of the program's own line; the stack trace shows the right one.

## Python (early)

Python is new in this release. Some operations still give wrong results, and large dictionaries are slow.

- Dictionaries and sets get slower with every entry: filling a dictionary with 1,000 entries takes about 0.2 seconds, with 4,000 about 4 seconds. Counter and defaultdict too.
- Some operations on the wrong types give a wrong value instead of a TypeError: `[1] - [1]` gives 0, `[1] + 1` gives "11", `"5" - 2` gives 3 and `"a" - 1` gives nan. `Counter(range(3))` counts wrongly, and set and Counter operators give wrong results.
- `math` only has ceil, cos, exp, fabs, floor, isfinite, isinf, isnan, log, pow, sin, sqrt and trunc.
- Many methods of str, bytes, int, float, list and tuple are missing, for example rstrip, count, title, format, bit_length and list.index; `%` formatting fails too.
- Reading a missing attribute gives an undefined value that prints as empty text instead of an AttributeError; `__getattr__` isn't used.
- Arithmetic and comparisons on IntEnum members, dates as dictionary keys, and `key=` in max and min fail.
- Generators have no `send` or `close`, and `throw` doesn't give the next value. `async for` over an async generator function and async comprehensions don't work.
- asyncio has run, sleep, gather, create_task, wait_for, timeout, TaskGroup, Lock, Event and Queue. Semaphores, streams, `Queue.shutdown` and the event loop itself aren't available.
- A list, dictionary or record that contains decimal numbers or functions is passed to a package as a copy. Changes the package makes during the call come back; later changes on either side aren't seen by the other until it's passed again.
- A function assigned to a class after its definition (`A.f = g`) can't be called as a method; define it inside the class.
- numpy results and json.loads return whole decimal numbers without .0, and a text with a lone surrogate from json.loads or a package isn't equal to the same text in the source.
- Python programs can't import Lua files or packages written in Lua.
- Native programs have no global fetch yet; use the HTTP module.
