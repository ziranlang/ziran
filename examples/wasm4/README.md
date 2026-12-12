# Star Drift

Run these commands in the root Ziran checkout with the submodules and native LÖVE dependencies installed.

```sh
./ziran build examples/wasm4/main.ts --target zx -o build/star-drift.zx
./ziran run build/star-drift.zx
```

Move the star with the arrow keys. Hold X to change its color and play a rising note.

`cart.c` contains the whole game. `wasm4.h` selects the [ZX cartridge module](../../modules/wasm4), and `main.ts` registers the C callbacks with the player. To use the same source in a WASM-4 C project, copy `cart.c` into that project and use the stock header there.
