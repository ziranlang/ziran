# Ziran

Ziran compiles TypeScript, JavaScript, Lua, C99, Python and a subset of Java
into a portable `.zx` file. Run the same [ZX01 image](https://git.waozi.xyz/ziran/zx-spec/src/branch/master/docs/zx/image.md) on a
native host or package it for the web or Android.

## Build and run

The command-line tools need a C11 compiler, Make, Python 3 and `ar`.
Initialize the pinned dependencies from the repository root. Use a checkout
with symbolic links enabled. The SDK reads its wire headers and fixtures from
`spec/zx-spec` and its portable loader and execution engine from `zx-runtime`.

```sh
git submodule update --init --recursive
./ziran build examples/greetings/main.ts -o build/greetings.zx
./ziran run build/greetings.zx
```

To run the example directly, use `./ziran run examples/greetings/main.ts`.

## Explore

- [Examples](examples/) and [SDK modules](modules/README.md)
- [CLI and runners](docs/cli.md) · [Web development](docs/web.md) · [Packaging](docs/packaging.md)
- [Architecture](docs/architecture.md) · [Adding a module](modules/compatibility.md) · [Language coverage](tests/coverage/README.md)
