# Examples

Each example is one folder. Its entry is `main.*`. Build and run any entry from
the Ziran checkout:

```sh
./ziran build examples/hello-world/main.lua -o build/hello-world.zx
./ziran run build/hello-world.zx
```

For `greetings`, `sum`, `lua-total` and `wasm4`, choose `main.ts`, `main.js`,
`main.lua`, `main.py`, `Main.java` or `main.c`. The TypeScript and JavaScript
versions of `sum` use a signal. The other four update a local variable.

The interface examples have `main.tsx`, `main.jsx`, `main.lua` and `main.c`
entries. Larger examples share screen components across those entries. Lua
marks the view with `--!view` and C exports `zx_view(void)`. Python defines a
top-level `zx_view()` and Java a `public static Object zx_view()`, as in
[hello-window](hello-window).

To compile from SDK sources in this checkout when a folder also contains a
standalone package manifest, select the checkout with `--sdk-from .`.

```sh
mkdir -p examples/two-counters/build
ZIRAN_ROOT="$PWD" build/ziran-compile encode examples/two-counters/main.c \
  --sdk-from . -o examples/two-counters/build/c.zx
```

## Start here

| Folder | What it shows |
| --- | --- |
| [hello-world](hello-world) | The same console program in TypeScript, TSX, JavaScript, Lua, Python, Java and C. Compare their `.zx` images. |
| [hello-window](hello-window) | The smallest window: one heading. |
| [windows-app](windows-app) | A Windows program from three files. See [Windows](../docs/windows.md). |
| [greetings](greetings) | Console output from functions in a second module. |
| [terminal-list](terminal-list) | A checklist that runs inside a terminal, with keyboard, mouse and paste. |
| [sum](sum) | A headless script with a signal. |
| [counter](counter) | A reactive counter with app metadata, an icon and a social image. |

## Interface

| Folder | What it shows |
| --- | --- |
| [elements](elements) | Headings, inline text, lists and tables. |
| [css](css) | A component styled by an imported stylesheet. |
| [accessibility](accessibility) | ARIA roles, labels and a live region. |
| [html-controls](html-controls) | Native HTML form controls. |
| [account-forms](account-forms) | A forms cookbook. |
| [react](react) | A React-style app. |
| [trails](trails) | A field guide with inline vector art and three routes. |
| [two-counters](two-counters) | Two counters from one component module. |
| [desktop](desktop) | A folder view. |
| [terminal](terminal) | A shell window. |
| [icons](icons) | The icon set. |
| [i18n](i18n) | Translated text. |
| [three](three) | A 3D scene. |
| [mui](mui), [material-gallery](material-gallery) | Material components. |
| [cui](cui), [cui-gallery](cui-gallery) | CUI components. |

## Languages and frameworks

| Folder | What it shows |
| --- | --- |
| [frameworks](frameworks) | LÖVE, Marked, React, Three and xterm from C, JavaScript, Lua and TypeScript. LÖVE also has `love.py` and `LoveOrbit.java`. |
| [core](core) | Every core module from all six languages. |
| [module-libraries](module-libraries) | Shared SDK libraries from all six languages. |
| [python-libs](python-libs) | Python-compatible libraries from all six languages. |
| [raylib](raylib), [raygui](raygui) | raylib and raygui samples per language. |
| [gdx](gdx) | A Java libGDX game. |
| [lua-total](lua-total) | A Lua program with module consumers. |
| [wasm4](wasm4) | A WASM-4 cartridge. |
