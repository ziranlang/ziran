# CUI sampling console

Set a target with the slider and select **Record sample** to add it to the
chart. Both consoles keep the most recent 24 samples. The TypeScript console
also lets you switch themes and clear the history after confirmation.

`main.tsx` builds the TypeScript view. `main.lua` owns the Lua view and its
state, and `lua-window.tsx` mounts it in a Ziran window. Both use the published
`ziran/cui/cui` entry. In Lua, `require("ziran/cui/cui")` resolves that entry
through the project lock at build time.

## Restore and check

Run these commands from the Ziran checkout. The type check reads the declarations
installed with the locked package.

```sh
(cd examples/cui && ../../ziran install)
python3 tools/check-installed-types.py examples/cui/tsconfig.json
./ziran check examples/cui/main.tsx
./ziran check examples/cui/lua-window.tsx
```

The [package manifest](ziran.toml) pins the CUI revision. After changing that
pin, run `(cd examples/cui && ../../ziran update)` and review the new
[lockfile](ziran.lock).

## Build and run on Linux

```sh
for entry in main lua-window; do
  ./ziran build "examples/cui/$entry.tsx" -o "examples/cui/build/$entry.zx"
  ./ziran build "examples/cui/build/$entry.zx" --target native \
    --sdk-from "examples/cui/$entry.tsx" -o "examples/cui/build/$entry"
done
```

Run `examples/cui/build/main` or `examples/cui/build/lua-window`. Each executable
uses its portable image and the CUI host files from the installed package.
