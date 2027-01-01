# Ziran

Ziran compiles TypeScript, JavaScript, Lua, C99, Python and subsets of Java and Go
into a portable `.zx` file. Run the same [ZX01 image](https://git.waozi.xyz/ziran/zx-spec/src/branch/master/docs/image.md) on a
native host or package it for the web or Android.

For a single-file Go `package main`, run `./ziran run src/compiler/frontends/go/tests/main.go`.
See [Go grammar coverage](https://git.waozi.xyz/ziran/coverage/src/branch/master/go/README.md) for the tested scope and limitations.

## Build and run

The command-line tools need a C11 compiler, GNU Make 4.2+, Python 3 and `ar`.
`CC` builds the compiler. On x86-64 Linux with glibc, `make SELF=1` builds it with
[Ziran itself](docs/cli.md#compile-c-to-a-linux-program) instead, several times faster. `CC`
then builds the first compiler once. To always do so on your computer, put
`ZIRAN_SELF ?= 1` in `~/.config/ziran/build.mk`.
`ziran-run` needs system libraries, which `CC` links. `make TCC=1` builds it with
[TCC](https://repo.or.cz/tinycc.git) instead, faster. TCC does not optimize: `ziran-run`
interprets about three times slower. Without a recent `tcc` on `PATH`, the first such build
fetches it with `git` and compiles it with `cc`. `ZIRAN_TCC ?= 1` is its setting.
Native applications (`--target native`), Android and `--aot` still need Clang. For
tools that you give to others, `make production` rebuilds all of them with Clang.
Initialize the pinned dependencies from the repository root. Use a checkout
with symbolic links enabled. These three repositories define the toolchain.

- [Specification](https://git.waozi.xyz/ziran/zx-spec) at `spec/zx-spec` defines the wire format and conformance tests.
- [Runtime](https://git.waozi.xyz/ziran/zx-runtime) at `zx-runtime` loads and executes images.
- [Compiler](https://git.waozi.xyz/ziran/ziran-compiler) at `src/compiler` builds images from source.

```sh
git submodule update --init --recursive --depth 1 -- spec/zx-spec zx-runtime zx-runner src/compiler src/ui src/platform
./ziran modules install
./ziran build examples/greetings/main.ts -o build/greetings.zx
./ziran run build/greetings.zx
```

To run the example directly, use `./ziran run examples/greetings/main.ts`.

The first install downloads the modules needed for the command-line tools.
`./ziran modules install sqlite` adds SQLite and its dependencies.
`./ziran modules install --all` restores all recorded sources. To get the
latest source of every SDK module and update [the lock](modules/versions.json),
run `./ziran modules update`. See [source development](modules/repositories.md#source-development).
The website and [coverage suites](https://git.waozi.xyz/ziran/coverage) are optional.
A default recursive checkout skips both. To measure coverage, run
`git submodule update --init --checkout --depth 1 -- tests/coverage`.
For a small source download with no historical branches or tags, use
`git clone --single-branch --no-tags --depth 1 https://git.waozi.xyz/ziran/ziran.git`.

## Explore

- [Examples](examples/) · [SDK modules](modules/README.md) · [Repository map](modules/repositories.md)
- [CLI and runners](docs/cli.md) · [Web development](docs/web.md) · [Packaging](docs/packaging.md)
- [Architecture](docs/architecture.md) · [Adding a module](modules/compatibility.md) · [Language coverage](https://git.waozi.xyz/ziran/coverage)
