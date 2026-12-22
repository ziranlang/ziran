# Star Drift

Run these commands in the root Ziran checkout with the shared host and audio providers installed.

```sh
./ziran build examples/wasm4/main.ts --target zx -o build/star-drift.zx
./ziran run build/star-drift.zx
```

Move the star with the arrow keys. Hold X to change its color and play a rising note.

`cart.c` contains the whole game. `wasm4.h` selects the [ZX cartridge module](../../modules/wasm4), and each entry registers the C callbacks with the typed C99 player. Entries are available in C, TypeScript, JavaScript, Lua, Python and Java. C and TypeScript images contain no Lua or LÖVE module bodies. To use the same source in a WASM-4 C project, copy `cart.c` into that project and use the stock header there.
