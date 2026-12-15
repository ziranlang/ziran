# Shared C99 Python-compatible libraries

These examples call shared C99 implementations in the [SDK packages](../../modules/README.md) through
`zxv_export`. Python, TypeScript, JavaScript, Lua, Java and C reach the same
library code. Java uses the named binding in `java.bindings` to call `bridge.c`,
which runs the C example. Tk requires the Linux Tcl/Tk 8.6 host.

Each frontend also calls the shared `colorsys` conversions, `fnmatch` filename
patterns, `textwrap` paragraph wrapping and `shlex` shell argument quoting. The
`shlex` entry provides `split`, `quote` and `join`; its lexer class and source
inclusion API are not implemented. The Python coverage fixtures compare
their observable values and options with CPython 3.13; these examples demonstrate
the same module entries through all six frontends.

```sh
./ziran run examples/python-libs/main.py
./ziran run examples/python-libs/main.ts
./ziran run examples/python-libs/main.js
./ziran run examples/python-libs/main.lua
./ziran run examples/python-libs/main.c
./ziran run examples/python-libs/Main.java
```

The examples create and destroy a Tk window. For headless verification, scrub
display credentials and run each command on a private `xvfb-run -a` display.
