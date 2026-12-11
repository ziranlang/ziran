# Applications

This directory contains specific products with their own identity, behavior,
assets and release lifecycle. Group related products by their owner or product
family. Waozi products live in [`waozi/`](waozi/README.md), including Dew, Entity,
Habits, Jungle, Lumi and Shovey. Kryon applications live in
[`kryon/`](kryon/README.md). [Harmony](https://git.waozi.xyz/harmony/harmony)
lives in the private `harmony/` submodule and pins its own applications.
Standalone applications include
[Taiji](taiji/README.md) and [Autotrade](autotrade/README.md).

Generic building blocks belong in [`../modules/`](../modules/README.md), where
any application can use them. Compiler, execution and platform implementation
belongs in `src/`. Development samples belong in `examples/`; they are not
released products. The former `apps/probe` translation window is now the
[`examples/i18n`](../examples/i18n/README.md) development example.

Run `ziran install` in the app directory before checking or building it.
Declare its dependencies in `ziran.toml` and use `ziran update` to refresh
its committed `ziran.lock`.

Applications may depend on other applications through their public contract.
An installed dependency has one stable identity and shared installation;
consumers must not carry a separate private copy of its account or application
state. An importable view or pure helper does not initialize the standalone app.

Application source repositories remain independent of the Ziran core. Their
source and generated output stay in those repositories. Ziran tracks each Git
submodule revision and this hierarchy's README files. Moving an application
within this hierarchy preserves its Git history. Generic modules are also pinned Git submodules;
see [`../modules/repositories.md`](../modules/repositories.md).
