# Kryon applications on Tao: Explorer, Terminal and Workbook

Owner, 2026-12-09: make an `apps/kryon` folder for applications built with
Ziran that are not modules but actual apps, porting Explorer, Workbook and
Terminal there, each in its own repository.

## Goal

`apps/kryon` collects the Kryon application ports. Every application is its own
Gitea repository in the new `kryon` organization, pinned as a Git submodule
from the Tao root, parallel to `waozi-apps` under `apps/waozi`. The legacy
Kryon Labs sources under `legacy/kryonlabs/` are read-only behavior references;
the ports are new TS/TSX applications compiled by Tao's compiler against the
C modules under `modules/`.

| Application | Behavior reference | Repository | Lane |
| --- | --- | --- | --- |
| Explorer | `legacy/kryonlabs/explorer` | `kryon/explorer` at `apps/kryon/explorer` | `glm-ziran-kryon-explorer` |
| Terminal | `legacy/kryonlabs/terminal` | `kryon/terminal` at `apps/kryon/terminal` | lane 4 (separate task) |
| Workbook | `legacy/kryonlabs/workbook` | `kryon/workbook` at `apps/kryon/workbook` | `glm-tao-workbook-tao-app` moves its own checkout from `apps/waozi/workbook` |
| Modules | new site (no behavior reference) | `kryon/modules` at `apps/kryon/modules` | this session: modules catalog site and Ziran organization cleanup |

The running Workbook task moves its own checkout; nothing else touches
`apps/waozi/workbook`.

## Status

- Explorer: hierarchy landed; repository and submodule pinned; port in progress.
- Terminal: hierarchy row marked porting; its lane creates the repository and
  submodule itself.
- Workbook: hierarchy row marked porting; its lane moves the checkout itself.
- Modules: the site reads the `ziran` organization from Gitea at run time
  through `ziran/http` and caches it in SQLite through the new `ziran/sqlite`
  C module (Linux, Android and web providers). Unchanged repositories cost no
  fetches. Native: live read, offline restart from the cache and pickup of a
  newly pushed module verified. Web: verified in headless Chromium with the
  cross-origin check disabled. Open: Gitea `[cors]` for the site's origin, the
  `ziran/sqlite` package publication (then `ziran.toml` gains it), and a
  deploy target.

## Module needs

All modules stay C (Phase 6b). Explorer's filesystem surface starts from
`modules/namespace` (typed `namespaceRequest`: list, read, write, mkdir,
remove, cd). Capabilities that the reference takes for granted and that no
module provides yet are coordinated through the owner with the Phase 6b lanes
(`codex-ziran-c-modules-core-data`, `glm-ziran-c-modules-ui`) before shared
module edits:

- Trash (move to trash, restore, empty) for Delete.
- File watching for automatic reload.
- Thumbnails and binary image reads for grid image thumbnails and previews.
- MIME discovery and open-with delegation for Open and Open With.

## Verification

- `make check` and `npm run format:check` stay green in the Tao root.
- Each application builds a native binary with `ziran build --target native`
  and runs on a private Xvfb display; Explorer is driven against a temporary
  directory and compared with the reference build.
- Each milestone is committed and pushed as Waozi; pushes report "pushed, CI
  not checked yet".

## Ziran organization cleanup

Legacy repositories with `.zi` sources leave the `ziran` organization for the
archived `ziran-archive` organization (transferred, never deleted) when a C
module takes over the name.

| Legacy repository | New C module | Status |
| --- | --- | --- |
| `ziran/sqlite` | `modules/sqlite` (`ziran/sqlite`) | Done: legacy archived as `ziran-archive/sqlite` |
