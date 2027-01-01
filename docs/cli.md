# Command line and runners

Run the examples from the root of a Ziran checkout. See the [quick start](../README.md)
for the build requirements and [packaging](packaging.md) for web and Android builds.

`ziran --version` prints the version of the SDK, `ziran --help` the commands.

## Run a project

`ziran .` is shorthand for `ziran run .`.
`ziran run`, `zx run .` and `zx run path/to/app`
select the project's `[package] entry`, `[app] source` or a named `[entries]`
source (directory name, `main` or the only entry). Pass arguments with `zx run -- args`.

Without a declared entry, `run` looks for `main`, `app`, then `index` in the
project root and `src/` for each name. It recognizes Lua, C, assembly, TypeScript, TSX,
JavaScript, Python, Java and HTML. If two extensions match, specify the source explicitly.
When `ziran.toml` is missing, running a directory creates an `[entries]` table
for the discovered file. Running a file directly leaves the project unchanged.

## Build a native compiler for selected languages

From the SDK root, pass a comma-separated list of frontend packages.

```sh
make compiler-languages LANGUAGES=c99
make compiler-languages LANGUAGES=go,lua
```

The first command writes `build/ziran-compile-c99`. The second includes Go's
TypeScript dependency and writes `build/ziran-compile-go-lua-typescript`.
The filename lists all included languages in sorted order. Run that binary
with the usual `build`, `check` or `encode` arguments. A selection without C
uses the full SDK compiler at build time to prepare library records under
`build/library-records`. The default `build/ziran-compile` retains all languages.

## Compile with a portable compiler

`ziran portable build`, `check` and `encode` use local ZX compiler images.
Prepare the languages you need from the SDK root. This example builds a
TypeScript compiler and the complete compiler for mixed programs.

```sh
make -s build/ziran-compile build/ziran-run
mkdir -p build/compilers
python3 -B src/compiler/tools/bootstrap.py --languages typescript -o build/compilers/typescript.zx
python3 -B src/compiler/tools/bootstrap.py -o build/compilers/all.zx
./ziran portable build examples/hello-world/main.ts --target zx -o build/hello.zx
```

Use the package name for both `--languages` and the image filename, for
example `c99.zx` for C and assembly, `kotlin.zx` for `.kt` and `.kts`, or
`typescript.zx` for JavaScript and TypeScript. Set `ZIRAN_COMPILER_IMAGES`
to use another local image directory. The SDK still supplies library records
and shared JVM tables. Each compiler checks the SDK version before building.

An SDK can supply `images.sha256` beside the local images. Generate it from
trusted local builds with `python3 -B tools/compiler-catalog.py --base URL
IMAGE...`. Use an HTTPS directory or an absolute `file:///` directory URI.
The generator checks each image's SDK version and exact language set. For
Java and Kotlin it also checks the shared table and calendar helper. It
prepares `build/library-records` for the listed compilers that omit C. Keep
those records and the required SDK modules with the launcher. The generator
writes a local catalog and never uploads anything. Keep this catalog with
the SDK, separate from the download location. For each listed compiler the
launcher verifies local or cached bytes against the pinned digest. It uses
`curl` only when a listed image is missing or its cached bytes have changed.
A verified image works offline. An unlisted missing compiler is an error.

When an import requires another language, the launcher retries once with
`all.zx` and remembers a successful choice in the user cache. Editing the
entry, switching image directories or changing a catalog digest invalidates
the hint. Syntax errors and SDK
version errors stop immediately. Use a new output path for each build.

## Compile assembly to a portable ZX image

Save this x86-64 program as `main.s`. It prints `ZX` and exits with status zero.

```asm
.text
.globl main
main:
    push %rbp
    mov %rsp, %rbp
    mov $6, %edi
    imul $15, %edi
    call putchar
    mov $88, %edi
    call putchar
    mov $10, %edi
    call putchar
    xor %eax, %eax
    leave
    ret
```

Build once in a project with `ziran.toml` or a Git root. The `direct`
distribution selects the standard Android edition. Each command after the
build reads the saved image and works after removing `main.s`.

```sh
ZIRAN_DISTRIBUTION=direct ./ziran build main.s -o build/app.zx
./ziran run build/app.zx
./ziran zx2native build/app.zx -o build/local
./ziran zx2wasm build/app.zx -o build/browser.wasm
./ziran zx2apk build/app.zx -o build/mobile.apk
```

Use `.s` for AT&T syntax and `.asm` or `.intel_syntax noprefix` for Intel
syntax. The [portable subset](../modules/asm/README.md#portable-zx-programs)
supports scalar integer operations, local control flow, a checked stack and
console I/O. Unsupported instructions fail at compile time. See
[packaging](packaging.md) for target requirements and companion files.

## Assemble a Linux x86-64 object

```sh
./ziran asm -Iinclude -DLEVEL=2 example.S -o build/example.o
./ziran asm --coff windows.S -o build/windows.obj
printf 'mov eax, 42\nret\n' | ./ziran asm --intel - -o build/answer.o
```

`asm` writes a relocatable ELF64 object by default. `--coff` produces Windows
AMD64 COFF, including `.pdata` and `.xdata` for `.seh_proc` functions with
annotated prologues. For `.S` files this selects `_WIN32`, `_WIN64`,
`__MINGW64__` and `__x86_64__` and omits Linux system include directories.
Use `.S` for the Ziran preprocessor
with optional `-D` definitions and `-I` include paths. `.s` and standard input
(`-`) take raw assembly. `-o -` writes binary data to standard output. The
default syntax is GNU AT&T. `--intel` starts in Intel mode without register
prefixes. Source directives can switch syntax within the file.

See the [assembler module](../modules/asm/README.md) for supported directives
and [instruction coverage](../tests/coverage/assembly/README.md) for how to
measure opcode support. The object needs a native linker to create an executable.

## Compile C to a Linux program

`ziran cc` compiles C99, C11 and C17 files to a dynamic program for x86-64 Linux with glibc
2.34 or later. Ziran reads the files, writes the machine code and links the program itself,
without another compiler, assembler or linker. It needs the system's C headers and
libraries, as other compilers do:

```sh
./ziran cc -O2 main.c parts.c -lm -o program
./ziran cc -c parts.c
./ziran cc main.c parts.o -lm -pie -o program
```

`-O0` to `-O3`, `-D`, `-U`, `-I`, `-include`, `-L`, `-l`, `-s`, `-pie` and `-std` work as in
GCC. `-j` says how many files it compiles at once, up to 4 by default; the program is the
same for any number. It stops at what it cannot compile, such as inline assembler,
calculations with `long double` or `#pragma pack`.

`--gpu` writes the bytes of the machine code on a Vulkan 1.3 GPU and reports the times. The
program stays the same, and `ziran cc` stops with a reason if there is no such GPU. This is a
small part of the work, so the build does not get faster by it. The first use after an update
takes some seconds longer, while the GPU's driver prepares the shaders.

Ziran's own compiler can be built with it: `make SELF=1`, or `ZIRAN_SELF ?= 1` in
`~/.config/ziran/build.mk`. The first time, `CC` builds the `ziran-compile` that does this
work. It stays in `~/.cache/ziran/first`. Delete it there to get a new one, or name another
one with `ZIRAN_FIRST`.

## Build a Go main package

Pass the source files together to `check` or `build`. The files share package
names and keep their own import aliases. Package `init` functions run in
file and declaration order before `main`.

```sh
pkg=src/compiler/frontends/go/tests/package
./ziran check "$pkg/main.go" "$pkg/helpers.go"
./ziran build "$pkg/main.go" "$pkg/helpers.go" -o build/package.zx
./ziran run build/package.zx
```

Specify all files explicitly. The compiler does not resolve Go modules.
See [Go coverage](../tests/coverage/go/README.md) for the tested subset.
For a sorting and binary search example, run
`./ziran run tests/coverage/go-stdlib/programs/slices.go`.
The [Go report](https://ziran.run/coverage/go) combines grammar and standard library
coverage. Filter by package or switch between grammar and library entries.

## Build and inspect an image

```sh
./ziran check examples/greetings/main.ts
./ziran build examples/greetings/main.ts -o build/greetings.zx
./ziran inspect build/greetings.zx
./ziran run build/greetings.zx
```

A Lua build writes only the `name.zx` image. A TypeScript library build also
writes a `.zx.d.ts` interface.

    ./ziran build examples/greetings/functions.ts -o build/functions.zx
    ./ziran inspect build/functions.zx

## Compile assembly to ZX

Choose the input architecture with the source filename. The x86-64 frontend
reads AT&T `.s`, GNU Intel `.asm` or NASM `.asm` with a NASM prologue such as
`bits 64`. For ARMv7 use `.arm.s`, `.arm32.s` or `.armv7.s` and select `.arm`
or `.thumb` in the source. For AArch64 use `.arm64.s` or `.aarch64.s`.
The entry label is `main`. Return its status in `eax`, `r0` or `w0` respectively.
See [the assembly module](../modules/asm/README.md) for supported instructions,
memory and external calls. Unsupported instructions produce a compile error.

```sh
./ziran build main.aarch64.s --target zx -o build/main.zx
./ziran run build/main.zx
./ziran zx2asm build/main.zx --arch arm32 -o build/main-arm.s
clang --target=armv7-linux-gnueabihf -c build/main-arm.s -o build/main-arm.o
```

The saved image is portable. Select the output architecture independently with
`--arch` on `zx2asm` or `build IMAGE.zx --target asm`. Omitting it uses the
host. Cross-exports use Linux GNU targets. For ARMv7, match the floating-point
calling convention of the application, runtime and linked libraries.

| Architecture | Other accepted names | Linux ABI |
| --- | --- | --- |
| `arm32` | `arm`, `armv7`, `armv7l`, `armhf` | ARMv7 hard-float |
| `thumb2` | `thumb-2`, `thumbv7` | Thumb-2 hard-float |
| `armel` | `arm32-soft`, `armv7-soft` | ARMv7 software floating point |
| `thumb2-soft` | `thumbv7-soft` | Thumb-2 software floating point |
| `aarch64` | `arm64` | AArch64 |
| `x86_64` | `x86-64`, `amd64` | x86-64 |

The two software targets pass floating-point arguments in core registers or
on the stack. Link against GNU EABI libraries with the `__aeabi_*` arithmetic
helpers. For example, reassemble a Thumb-2 export of the same image with

```sh
./ziran zx2asm build/main.zx --arch thumb2-soft -o build/main-thumb.s
clang --target=armv7-linux-gnueabi -mfloat-abi=soft -mthumb -c build/main-thumb.s -o build/main-thumb.o
```

## Compile to native code

```sh
./ziran build build/greetings.zx --target native -o build/greetings
./build/greetings
```

Native builds need Clang with opaque pointer support (`ZIRAN_CLANG`).
On Linux with Clang and LLD, export the optimized host assembly from that same image.

```sh
./ziran zx2asm build/greetings.zx -o build/greetings.s
clang -c build/greetings.s -o build/greetings.o
```

`build IMAGE.zx --target asm` invokes the same backend. Each `# ZX unit` marks
one input to the native ThinLTO link. The object contains the application code
and image data. Use `zx2native` to link the runtime and host providers.
The [Assemblium benchmark](../tests/benchmarks/assemblium/) compares a browser's
original NASM decoder with the saved-image build and its reassembled listing.

Inspect the IR with `./ziran emit-native build/greetings.zx -o build/greetings.ll`.

On POSIX hosts, native builds share compiled C runtime and provider objects in
the SDK's managed cache. Each build preprocesses its current sources and headers;
only matching preprocessed content, compiler tools and flags reuse an object.
Program code still compiles at `-O2`, and each executable links separately.
Set `ZIRAN_BUILD_JOBS=2` to limit C compilation to two jobs. An explicit
`make -jN` also limits the build helpers. `ZIRAN_BUILD_TIMINGS=1` reports the
number of compiled/reused C units and compilation/link times.

### Use the GPU

`--gpu` lets supported stages of ZX, native, AOT and package builds run on a Vulkan 1.3 GPU.
It is experimental, off by default and for Linux only. A ZX image is the same with and
without it. Afterwards the compiler names the stages that ran on the GPU and their times.

- `ziran package` and `ziran build app.zx --target aot` can compile every function on
  an x86-64 Linux host with `--gpu`. The CPU compiles the runtime adapter and links the
  library. To use the GPU by default for these two commands, create an empty file at
  `~/.config/ziran/gpu-aot` (or `$XDG_CONFIG_HOME/ziran/gpu-aot` when configured).
  Remove the file to undo the preference. Use `--no-gpu` for a single CPU build,
  including builds with `ZIRAN_ZX01_PROFILE`, which requires LLVM.
- With `--target native`, the GPU writes the x86-64 code of the program's functions, and
  Clang does not compile them. That is much faster for large programs. The finished program
  is slower than Clang's, because the code is simple. The build says how many functions
  have machine code. The runtime interprets the others, such as the start of a module,
  which runs once.
- C files of 1 MB and more are split into tokens. That saves less time than opening the GPU
  takes, so a ZX build only takes longer with it.

```sh
./ziran build examples/python-libs/main.c --target native --gpu -o python-libs
```

Without a usable GPU the build stops and says why. `ZIRAN_GPU` picks a device by a part of
its name, for example `ZIRAN_GPU=nvidia`. The [notes on the GPU parts](https://git.waozi.xyz/ziran/ziran-compiler/src/branch/master/gpu)
describe how they work.

## Runners

[ZX Runner](https://github.com/ziranlang/zx-runner) includes the host packages
for installation without the SDK. Run `python3 zx-runner/install.py` for the
current desktop account, then `zx program.zx`. On Linux the menu opens a file
picker. Compiling source still uses `ziran`. The `runner` targets below use the
`zx-runner` submodule for host configuration and packaging.

| Build                  | Output in `build/`            | Host                                                 |
| ---------------------- | ----------------------------- | ---------------------------------------------------- |
| `make runner`          | `ziran-run` + `zx-*.so`       | Linux console, libraries and X11 views               |
| `make runner-core`     | `zx-core`                     | POSIX console and library host, no display           |
| `make runner-portable` | `libzx.a`                     | C11 interpreter and launch API for custom hosts      |
| `make runner-windows`  | `ziran-run.exe` + `-runw.exe` | Windows x64, cross-built with MinGW                  |
| `make runner-web`      | `zx-runner.html` + host files | HTTP host for `zx-runner.html?image=greetings.zx`    |
| `make runner-android`  | `zx-runner.apk`               | Android document picker, console and Canvas views    |

`--exports` lists a library's public names. `--call twice '[21]' image.zx`
calls an export with JSON arguments. Provider profiles select services at
build time (`RUNNER_PROFILE=path/to/app.zx`). Runners execute program code
with the capabilities of the selected host.

## Start an app in a test

An app finds the user's records, account and keyring through the environment, also on a private
display. Start it with `tools/private-app`, never directly or with `xvfb-run` alone:

```sh
./ziran build app.tsx --target native -o build/app
tools/private-app -s "-screen 0 1100x800x24" build/app
tools/private-app --folder /tmp/app-records build/app   # the next start finds the same records
tools/private-app sh -c 'build/server & exec build/app' # a private server beside it
```

The app gets new, empty folders for its home, data, settings, cache, state and runtime files, a
display and a session bus of its own, and a network with loopback alone. The kernel keeps it from
the sockets that existed before (session bus, keyring, desktop). Of the user's home and of other
disks it sees only tools, the folder that holds the ziran checkout, and the project it starts in;
in the home it changes nothing. All of it ends with the command. A folder in the
user's home is refused with status 97, and so is a kernel without Landlock 10.

`ziran run` works inside with the libraries the compiler has downloaded, but compiles everything
anew. An app with locked packages first needs `XDG_CACHE_HOME=$PWD/build/test-cache ziran install`;
then start it with `tools/private-app env XDG_CACHE_HOME=$PWD/build/test-cache`. Variables that
begin with `ZX_` are dropped; pass one with `tools/private-app env ZX_NAME=value build/app`. Python
packages in `~/.local` are found with `PYTHONUSERBASE=$HOME/.local` before `tools/private-app`.

## Install the CLI and prepare previews

Run `make install-cli` to install `ziran` and `zx` in `~/.local/bin`.
It also prepares `build/compilers/c99.zx` and the matching native providers
in `build/ziran-compiler.pack`. Run `make compiler-host` to refresh just
these files. On a first `ziran portable build main.c --target zx -o main.zx`,
the driver verifies the archive and restores the providers into the user
cache without invoking Python or a C compiler. On Linux x86-64, the same
build prepares `build/compilers/c99.code` and `c99.sha256`. The launcher
checks the code against that digest before adding it to an empty cache.
The runner checks that the code matches both the compiler image and the
runner executable. Set `ZIRAN_KEEP_CODE=0` to disable reuse.

For LÖVE development, run `make install-cli native-host` with the native
libraries installed. This builds `build/ziran-native.pack` alongside the SDK.
`run` and `package` load matching libraries directly from this archive when
the user cache is empty, without starting Python or a C compiler.
Each game still compiles its own ZX image. A provider with changed inputs
builds from source. Run `make native-host` to refresh the SDK archive.

VS Code Play shares the browser host between previews with matching providers
and tools. Run `make preview-host` with the web SDK installed to create
`build/ziran-preview.pack`. The first preview can then use the optimized LÖVE
WebAssembly host even with an empty user cache. The compiler publishes a matching
pack directly under the requested output name. Node and Emscripten need not be
on PATH for that step. A pack belongs to its SDK location, provider configuration
and explicit build options. Browser-only changes rebuild
JavaScript while reusing WebAssembly when the provider configuration, native
sources, included headers and toolchain still match. Without a matching native
host, Play builds one with optimizations disabled to shorten compilation.
Each preview build compiles the project's own ZX image.
