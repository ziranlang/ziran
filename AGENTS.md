# Ziran

**One application, one portable `.zx` image.** Build with this checkout’s `./ziran`. Linux uses the native ZX renderer. Web and other targets package the same image. Never wrap a website, embed WebKit or implement another UI for a platform. Fix missing renderer, compiler or module support upstream. Verify the actual installed target and the portable image.

## Before adding or extending a module

Follow [Adding a Ziran module](modules/compatibility.md). First research existing Ziran and upstream C99 code, licenses and portability. Record the reuse decision. Extend the shared core once, keep upstream semantics in the adapter and isolate host I/O. Register every SDK package in [the catalog](modules/catalog.json). Provide runnable examples from every supported frontend, verify affected consumers, run `npm run check:core` and regenerate [the core directory](https://ziran.run/core) with `npm run site:core`.

## Architecture

- The ZX runtime must contain zero source-language policy, including in headers,
  instruction metadata, interpreter, native/AOT helpers, backend dispatch, build
  inputs, linked archives and web execution. Frontends lower syntax; explicit
  compatibility modules own conversions, indexing, object models and standard
  APIs for every language. Neutral typed arithmetic, memory and calls stay
  shared. Implement numeric algorithms in the value-free C99 math core first;
  adapters own coercion and API coverage. Never duplicate that core in runners.
  Follow [runtime conformance](tests/runtime-neutral/README.md): run the ratchet
  and gate self-tests for affected changes. Strict completion must fail while
  policy debt remains; a baseline, renamed helper or passing name search is
  never proof that extraction is complete.
- C99 powers the compiler, runtime, UI and all modules. Keep display dependencies out of headless tools and services. See [vision](docs/vision.md) for module boundaries and the Inferno/Limbo-inspired OS goal.
- Read the [ZX specification](docs/zx/image.md) before compiler, runtime or performance work. Commands and runtime readers support only the current image version; maintain one evolving ZX specification and preserve its wire magic and revision. Report which app and module bodies actually compiled, separately from the host. Use one optimization path across frontends. For [Shovey](tests/benchmarks/applications/shovey/README.md), compare validated Linux launch-to-exit medians against stock LÖVE with LuaJIT in the same run. Keep the 2× goal open until twice Ziran’s median fits within LÖVE’s. Report core suites, phases and regressions separately.
- Each `modules/` entry publishes typed C exports through `zxv_export` in `zx_module_init` ([C99](docs/c99.md)). UI uses `zx_ui_element` from `src/zx/ui/builder.h`. C99, TypeScript, JavaScript, Lua, Python and Java share one portable implementation. CSS stays CSS. Port touched TS modules to C. No `.zi` files. Share functionality through dependency headers. Generate declarations with `npm run bindings`.
- Platform I/O uses explicit host interfaces. Keep one `native.json` across providers. Existing `native("name")` bindings remain for migration and host operations. Platform-only implementations behind portable signatures are insufficient.
- Optimize once in the owning module. Verify general ZX improvements with another consumer.

## Coverage and UI

- When the owner requests a full JavaScript coverage update on the website, run the [complete measurement](tests/coverage/README.md#javascript--test262), retry confirmed failures of the measurement process as needed, validate the report and publish it through the normal site workflow without asking again. Check for an existing run or publication before starting one. Honor any explicit limit on the current request and keep failed and untested entries visible.
- Inventory distinct versioned public APIs reproducibly on `/coverage`. Extend existing suites for related behavior. Verify internals through consumers. Count untested members. Distinguish registered C99 exports, tested behavior, declarations and binary compatibility. React signatures live in C99.
- Use the standard ring grid. Group related cards, show name, scope and Passed/Failing/Untested only. Card opens the example, Details opens the report. Preserve links and framework actions. Keep explanations in drill-downs.
- Follow [TSX and CSS](docs/ui-components.md) and examples `react`, `trails`, `account-forms`, `mui`. Check phone and wide layouts on target. Run `npm run coverage:ui` for React, Material or CSS changes.

## Delivery

- Public modules belong to Gitea `ziran`. Verify anonymous access. Keep app repositories and their plans outside Ziran under `Projects/<owner>/<app>`. Never pin apps as submodules. Generic apps live in `Projects/kryon/`, products in `Projects/waozi/`, examples in `examples/`. Private `Projects/harmony/harmony/` owns orchestration, runtime discovery, dispatch and chat. Preserve independent histories. Keep local profiles untracked in `profiles/`.
- Declare dependencies in `ziran.toml`. `ziran update` refreshes committed `ziran.lock`. `ziran install` restores `modules/`.
- Every module has one `build/`, which holds only its latest version. Final artifacts lie flat in it, named by entry and target. What the next build reuses lies in `build/parts/<target>/` under fixed names, never with hashes or versions in them. Write nothing else, and no build results to `~/.cache`; `tests/build_places.py` checks that. Tests build in a temporary folder and remove it. See [build folders](docs/compiler-cache.md).
- Maintain readable source with braces, indentation, line breaks and separated stages. Run `npm run format` then `npm run format:check` on changed paths. Use clang-format 19 and pinned Prettier.
- Preserve wire bytes, identifiers and attribution. Verify actual interoperability. Post-quantum components alone prove no system-wide guarantee.
- Work directly in the canonical checkout of the repository that owns the change (each module is its own repository; see the Projects AGENTS.md). Commit only your own files and push to master; no copies, clones, worktrees or branches. Commit as Waozi <waozi@proton.me>. Push every finished change at once after its own quick tests; never hold it back for long suites, other sessions, a merge order or CI. Report CI, install and release separately.
