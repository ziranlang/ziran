# Shared C99 Python-compatible libraries

These examples call shared C99 implementations under `modules/python/` through
`zxv_export`. Python, TypeScript, JavaScript, Lua, Java and C reach the same
library code. Java uses the named binding in `java.bindings` to call `bridge.c`,
which runs the C example. Tk requires the Linux Tcl/Tk 8.6 host.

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
