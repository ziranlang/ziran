# Ziran

Ziran compiles TypeScript, JavaScript, Lua, C99, Python and subsets of Java and Go
into a portable `.zx` file. Run the same [ZX01 image](https://git.waozi.xyz/ziran/zx-spec/src/branch/master/docs/image.md) on a
native host or package it for the web or Android.

For a single-file Go `package main`, run `./ziran run src/compiler/frontends/go/tests/main.go`.
See [Go grammar coverage](tests/coverage/go/README.md) for the tested scope and limitations.

## Build and run

The command-line tools need a C11 compiler, GNU Make 4.2+, Python 3 and `ar`.
`CC` builds the compiler. On x86-64 Linux with AVX2 and BMI2, `make FTLC=1` builds it
with [FTLC](https://rysana.com/ftlc) instead, several times faster. Without FTLC 0.5.5
or later on `PATH`, that first build downloads and verifies it with `curl`. To always
use it on your computer, put `ZIRAN_FTLC ?= 1` in `~/.config/ziran/build.mk`.
FTLC cannot link system libraries, which `ziran-run` needs. `make FTLC=1 TCC=1` builds
the rest with [TCC](https://repo.or.cz/tinycc.git), so you need neither GCC nor Clang.
TCC does not optimize: `ziran-run` interprets about three times slower. Without a recent
`tcc` on `PATH`, that first build fetches it with `git`. `ZIRAN_TCC ?= 1` is its setting.
Native applications (`--target native`), Android and `--aot` still need Clang. For
tools that you give to others, `make production` rebuilds all of them with Clang.
On x86-64 Linux, `make SELF=1` builds the compiler with Ziran itself, faster than FTLC.
See [Compile C to a Linux program](docs/cli.md#compile-c-to-a-linux-program).
Initialize the pinned dependencies from the repository root. Use a checkout
with symbolic links enabled. These three repositories define the toolchain.

- [Specification](https://git.waozi.xyz/ziran/zx-spec) at `spec/zx-spec` defines the wire format and conformance tests.
- [Runtime](https://git.waozi.xyz/ziran/zx-runtime) at `zx-runtime` loads and executes images.
- [Compiler](https://git.waozi.xyz/ziran/ziran-compiler) at `src/compiler` builds images from source.

```sh
git submodule update --init --recursive
./ziran build examples/greetings/main.ts -o build/greetings.zx
./ziran run build/greetings.zx
```

To run the example directly, use `./ziran run examples/greetings/main.ts`.

## Explore

- [Examples](examples/) · [SDK modules](modules/README.md) · [Repository map](modules/repositories.md)
- [CLI and runners](docs/cli.md) · [Web development](docs/web.md) · [Packaging](docs/packaging.md)
- [Architecture](docs/architecture.md) · [Adding a module](modules/compatibility.md) · [Language coverage](tests/coverage/README.md)
