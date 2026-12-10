# Kryon applications

| Application | Scope | Entry | Status |
| --- | --- | --- | --- |
| [Explorer](explorer/README.md) | File manager with places, views, selection, navigation history, prompts and file operations | `explorer/explorer.tsx` | Porting from `legacy/kryonlabs/explorer` |
| [Terminal](terminal/README.md) | Terminal emulator with tabs, panes, scrollback, selection and settings | `terminal/terminal.tsx` | Linux native port verified against the legacy app |
| [Workbook](workbook/README.md) | Spreadsheet documents with formulas, styles and charts | `workbook/src/app.tsx` |
| [Modules](modules/README.md) | Website catalog of every Ziran module: descriptions, READMEs, entries, platforms, dependencies and published `.zx` releases | `modules/app.tsx` | Reads Gitea at run time with a SQLite cache; native and web builds verified, waiting for Gitea CORS and the `ziran/sqlite` package |

Kryon applications are complete applications built with Ziran that are not
modules. Each application is its own repository in the
[`kryon`](https://git.waozi.xyz/kryon) organization on Gitea, pinned
in this directory as a Git submodule, the same way that Waozi products are
pinned under [`../waozi/`](../waozi/README.md).

Each application owns its behavior, screens, translations and assets. Shared
UI, platform and system capabilities stay in [`../../modules/`](../../modules/README.md)
so every frontend can use them. Legacy Kryon Labs sources are read-only
behavior references only; the ports are new Ziran applications.

Run `ziran install` in the app directory before checking or building it.
Declare its dependencies in `ziran.toml` and use `ziran update` to refresh
its committed `ziran.lock`.

Run checks from the Ziran root with `npm run check:explorer` and the
application's own checks. Build output stays in ignored `build/` directories.
See each application's README for its current behavior, public interfaces and
porting status.
