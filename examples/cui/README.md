# CUI Sampling Console

The console uses the `ziran/cui` package. Rename the series, drag the target
slider, and record samples to update the line chart. Clear History opens a
confirmation dialog, and Switch Theme changes the console between light and dark.

This example pins the current C99 CUI package entry. Its staged ZX04 package
is checked separately from registry installation. Publishing that revision's
package is outside this change; the previous lock referred to an incompatible
older image and is not retained. Registry restore remains an open gate until
the exact pinned revision is published. No local source override is enabled.

Both entry points built as ZX04 images and native executables against the
verified staged binary for the pinned CUI revision.

After that package is available, resolve it and build from the Ziran checkout:

```sh
(cd examples/cui && ../../ziran update)
./ziran build examples/cui/main.tsx --target native -o examples/cui/build/main
./ziran build examples/cui/lua-window.tsx --target native -o examples/cui/build/lua-window
./ziran build examples/cui/main.tsx --target web -o examples/cui/build/main-web
```

Run `examples/cui/build/main` or `examples/cui/build/lua-window` on Linux.
Serve `examples/cui/build/` over HTTP and open `main-web.html` in a browser.
For Android, run `./android/build.sh build examples/cui/main.tsx` with the
Android SDK and NDK configured.

The Lua sample submits its controls and maintains its own state in `main.lua`.
`lua-window.tsx` supplies the Ziran window entry around the Lua view.
