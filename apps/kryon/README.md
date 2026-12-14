# Kryon applications

| Application | Scope | Entry | Status |
| --- | --- | --- | --- |
| [Explorer](explorer/README.md) | File manager with places, views, selection, navigation history, prompts and file operations | `explorer/explorer.tsx` | Linux desktop and browser |
| [Kanban](https://git.waozi.xyz/kryon/kanban) | File-backed project boards, filters and cards | `kanban/kanban.tsx` | Linux desktop and browser |
| [Modules](modules/README.md) | Catalog of Ziran modules with package versions, documentation and runnable examples | `modules/app.tsx` | Browser build verified against the live registry |
| [Terminal](terminal/README.md) | Terminal emulator with tabs, panes, scrollback, selection and settings | `terminal/terminal.tsx` | Linux desktop with portable VT replay |
| [Workbook](workbook/README.md) | Spreadsheet documents with formulas, styles and charts | `workbook/src/app.tsx`, `workbook/src/browser.tsx` | Linux desktop and browser |

Kryon applications are complete applications built with Ziran that are not
modules. Each application is its own repository in the
[`kryon`](https://git.waozi.xyz/kryon) organization on Gitea. Explorer,
Modules, Terminal and Workbook are pinned as Git submodules. Kanban has its
own checkout at `apps/kryon/kanban`.

Each application owns its behavior, screens, translations and assets. Shared
UI, platform and system capabilities stay in [`../../modules/`](../../modules/README.md)
so every frontend can use them.

Run `ziran install` in the app directory before checking or building it.
Declare its dependencies in `ziran.toml` and use `ziran update` to refresh
its committed `ziran.lock`.

Run `./ziran check apps/kryon/explorer/explorer.tsx` from the Ziran root
for Explorer. Use the other entries above for their respective apps.
Build output stays in ignored `build/` directories.
See each application's README for its current behavior, public interfaces and
supported hosts.

Run the [Kryon benchmarks](../../tests/benchmarks/kryon/README.md) on a private
display with `tests/benchmarks/kryon/run` from the Ziran root.

## Install Explorer and Terminal on Linux

From the Ziran root, restore the locked SDK packages and build the Linux
executables from the portable ZX images. The new Terminal view requires the
[Terminal SDK publication](../../plans/2026-12-12-portable-desktop.md#terminal-package-delivery)
before a fresh checkout can restore that version.

```sh
set -e
for name in explorer terminal; do
    app=apps/kryon/$name
    (cd "$app" && ../../../ziran install)
    mkdir -p "$app/build"
    ./ziran build "$app/$name.tsx" --target zx -o "$app/build/$name.zx"
    ./ziran build "$app/build/$name.zx" --target native \
        --sdk-from "$app/$name.tsx" -o "$app/build/$name"
done
apps/kryon/install-desktop
```

The installer updates the `explorer` and `terminal` commands in `~/.local/bin`
and their desktop entries. Explorer opens your home directory and makes the
local filesystem available. To restrict file browsing, set `ZX_NAMESPACE_ROOT`
when launching Explorer. Press F4 to open Terminal in the selected directory.
Local shells require a host with PTY and drawing support.
