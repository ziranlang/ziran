# Ziran development rules

- Ziran's compiler, runtime and UI are written in C. Use only this checkout's
  `./ziran` and its own toolchain to build and run TypeScript/TSX sources.
- Keep the execution core usable without UI: command-line tools, services and
  libraries must not require a display server or link graphical dependencies
  unless they explicitly use a graphical capability.
- The long-term goal is a portable operating system inspired by Inferno and
  Limbo, using ZX images as the shared executable/module format. Read
  `docs/vision.md` when changing architecture or module boundaries.
- For ZX compiler, runtime or performance work, read the [ZX03
  specification](plans/zx03/README.md) alongside the [ZX02 contract](docs/zx02.md).
  Distinguish a compiled host from compiled application and module bodies.
  Identify the tier actually executed by the package. Keep all frontends and
  portable C99 modules on one shared optimization path.
- For the [Shovey 2× goal](plans/zx03/acceptance.md), compare validated Linux
  launch-to-exit medians against stock LÖVE with LuaJIT in the same run.
  Keep the goal open until `2 × median(Ziran) ≤ median(LÖVE)`. Report core
  suites, individual phases and speedups over prior ZX versions separately.
- C99 is the core language. Every module under `modules/` is written in C:
  its logic, its UI components (built with `zx_ui_element`,
  `src/zx/ui/builder.h`) and its host providers. Every module implementation
  must compile into portable ZX for native and browser runners. Keep platform
  operations behind explicit host interfaces; a ZX interface around a
  target-specific implementation does not meet this requirement. TS/TSX,
  Lua (see `docs/lua.md`) and C are frontends. A module entry is a C file that
  publishes typed values with `zxv_export` in `zx_module_init`
  (`docs/c99.md`); C, TS and Lua import that one entry, and
  `npm run bindings` generates its editor declarations. A TS entry not yet
  ported is only a thin typed interface importing its C implementation.
  Existing `native("name")` bindings remain during migration and for
  host operations; maintain one `native.json` for their Linux, Android and
  browser providers. CSS
  stays as CSS resources. Never add module logic in TS. Port a TS module you
  touch to C (`plans/2026-12-09-lua-love-shovey.md`, Phase 6b). There are no
  `.zi` files. Generic logic belongs in its own module, and other modules use
  it through dependency headers, never copies.
- For API ports, coverage or shared optimizations, use the
  [compatibility guide and task prompts](modules/compatibility.md). Trace the
  requested operation through existing modules first. Keep upstream naming,
  state and error semantics in a thin C99 adapter. Implement and optimize
  common operations once in their owning module. Change ZX only for general
  execution improvements and measure the effect on another consumer.
- Track a distinct, versioned public API on `/coverage` when its scope can be
  inventoried and measured reproducibly. Extend an existing suite for new
  behavior within that scope. Internal helpers and optimizations get verified
  through their consumers. Keep untested members in the total and distinguish
  exported names, observed behavior and binary compatibility.
- Every Ziran module belongs to the `ziran` Gitea organization, including UI
  modules, library forks and modules used by a standalone app. All modules
  must be public. Verify anonymous access when creating or transferring one.
  Only generic standalone applications built with Ziran belong to `kryon`.
  Internal operations repositories such as `mesh-ops` may stay private.
  Keep Harmony agent orchestration, runtime discovery, dispatch and chat in
  private Harmony repositories. Generic modules and apps expose reusable
  interfaces without those policies.
- Keep generic reusable functionality under `modules/`. Released Waozi products
  belong under `apps/waozi/{dew,entity,habits,jungle,lumi,shovey}`. Kryon
  applications (Explorer, Terminal, Workbook, Kanban, Modules), each its own
  `kryon` repository, belong under `apps/kryon/`. Harmony-specific apps built
  on them, each its own `harmony` repository, belong under `apps/harmony/`;
  the generic apps stay free of Harmony code. Apps may be written in
  TS/TSX, Lua or C. Development examples belong under `examples/`. Local
  profiles (test keys, the Harmony kanban profile) live in the untracked
  `profiles/`. Preserve each independent repository's history.
- When building a screen, use [the TSX and CSS guide](docs/ui-components.md)
  and the runnable examples in `examples/react`, `examples/trails`,
  `examples/account-forms` and `examples/mui`. Check the result on its target
  renderer at phone and wide sizes. For changes to React, Material or CSS,
  `npm run coverage:ui` measures the pinned inventories.
- On `/coverage`, reuse the standard ring card in one organized grid. Keep
  related entries adjacent. Show only the name, measurement scope when needed,
  and Passed, Failing and Untested. Preserve both direct actions on framework
  cards. The card opens the live example and Details opens its report. Keep
  linked counts available. Keep explanations, lists and tables in the
  drill-downs. Do not add parallel sections or custom card designs. Measure
  C99 public exports from the registered C entries independently of editor
  declarations. Keep export checks separate from behavior tests. React entries
  own their signatures in C99. Generate editor bindings from those entries.
- Apps declare module packages in `ziran.toml`. Use `ziran update` to refresh
  the committed `ziran.lock` and `ziran install` to restore `modules/`.
- Builds: each project (the root, every module, every app) has one flat
  `build/` holding only final artifacts named by entry and target (`workbook`,
  `workbook.zx`, `workbook.apk`). No subfolders in `build/`. Intermediates
  (generated C, objects, package staging) live in a per-project cache outside
  the source tree and are deleted after a successful build. Each build
  replaces its own old artifacts. Delete private and scratch builds as soon as
  their check is done. Never keep old builds.
- Write source for humans: use normal indentation, braces, descriptive names
  and proper line breaks. Never minify, compress or code-golf source files.
  Separate functions and logical stages with blank lines. Generated deployment
  output may be optimized; maintained source must remain readable.
- Run `npm run format` on changed source and `npm run format:check` before
  committing. C and Java use clang-format 19; TS, TSX, JS and CSS use the pinned
  Prettier dependency. Keep formatter configuration checked in.
- Keep original released wire bytes, persisted identifiers and attribution
  intact. Post-quantum algorithms are architectural building blocks, not proof
  that every system layer is quantum-safe. Verify real provider interoperation.
- Work in the current canonical checkout on `master`; no worktrees or clones.
  Stage only owned paths. Verify and push milestones to the verified Gitea
  origin as Waozi <waozi@proton.me>. Do not claim CI, release or installation
  from a commit or build alone.
