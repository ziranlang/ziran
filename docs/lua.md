# Lua sources

Ziran targets Lua 5.1 with selected LuaJIT extensions. The [coverage report](https://ziran-lang.org/coverage/lua) compares programs with Lua 5.1.5 and LuaJIT 2.1.1737090214 separately. Lua and TypeScript
modules share one runtime. Try the same image on the ZX runner and as a
[native executable](architecture.md#native-compilation).

```sh
./ziran check examples/lua-total/main.lua
./ziran build examples/lua-total/main.lua -o build/total.zx
./ziran run build/total.zx
./ziran build build/total.zx --target native -o build/total
build/total
```

## Modules

Each `.lua` file is one ZX module. Its chunk runs as the module initializer,
and the value it returns is the module's default export.

- At build time, `require("x.y")` with a literal name looks for `x/y.lua`,
  `x/y/init.lua`, `x/y.ts`, `x/y.tsx`, `x/y/index.ts`, `x/y.zx`, `x/y.c` or
  `x/y/index.c` beside the entry file, then
  under `modules/`. `require("./x")` is relative to the requiring file.
  Found modules are compiled into the program and initialize before the
  requiring module.
- Requiring a TypeScript or C module returns an object of its exports. Use
  `require("./widget.c")` for C and `require("./preview.css")` for stylesheets.
- TypeScript imports a Lua module's returned value with
  `import thing from "./thing.lua"`; it has type `any`.
- Other `require` calls use `package.loaded` and `package.loaders` at run time.
  The default loaders check `package.preload` and search `package.path` for
  Lua files. `module` and `package.seeall` are available for Lua 5.1 modules.
- Stock Lua 5.1 shared libraries need the `lua_State` ABI. Use Ziran native
  providers for C extensions.

To start a UI directly from Lua, put `--!view` on the first line of the entry
file and return its root element. A plain Lua entry still runs as a script.
See the Lua tab in the [CUI button](https://ziran-lang.org/cui/button) and
[Material UI button](https://ziran-lang.org/mui/button) examples.

For dynamically typed parameters or nested properties, `table.array(a, b, c)`
builds a ZX array and preserves `nil` positions. `table.torecord(t)` copies
string keys into a ZX object. Both operations are shallow. Convert nested tables
explicitly. Other languages can read, set and loop over a Lua table as it is. They
can't yet list its keys or turn it into JSON; use `table.torecord` for that.

A Lua program that uses a global provided by a module, such as `love`, gets
that module automatically. The module's `native.json` declares it under
`"lua"`. A `conf.lua` beside the entry runs before it, as in LÖVE. See
[modules/love](../modules/love/README.md).

## Values

| Lua | ZX |
| --- | --- |
| nil | undefined (TypeScript `null` also reads as nil) |
| boolean, number | boolean, IEEE-754 double |
| string | string holding one byte per unit |
| table | table: array part, hash part, metatable |
| function | closure |
| userdata | C object from a native module, with methods |

Strings cross the boundary as text. A Lua string passed to a TypeScript
function, or read by TypeScript from a table, becomes UTF-16 text. A
TypeScript string used by Lua becomes UTF-8 bytes. TypeScript reads a Lua
table as a record and as a zero-based sequence: index 0 is Lua key 1, and
`length` is the sequence border. Lua sees TypeScript arrays one-based. A Lua
table passed to a TypeScript parameter typed as an array or a record arrives
as a copy of that kind, so `sha.digestSha256({97, 98, 99})` works from Lua.
`require("crypto.sha256")` finds `modules/crypto/sha256.ts`.

Multiple results and varargs travel as value packs. Calls from TypeScript or
C receive the first result.

Call the methods of lists and byte views from other languages with a colon, as in
`bytes:subarray(1)`. `bytes.subarray` alone is a function that takes the view first.

## Supported

- The whole Lua 5.1 grammar, plus `goto` and labels, and the `\x`, `\z` and
  `\u{}` string escapes.
- Metatables with `__index` and `__newindex` chains, `__call`, `__concat`,
  `__eq`, `__lt`, `__le`, `__tostring` and `__metatable`.
- Varargs, multiple assignment and results, proper tail calls, closures
  capturing fresh loop variables, coroutines, `pcall`, `xpcall` and `error`
  with any value.
- Errors report `module:line:`, name the variable involved ("attempt to
  index local 't' (a nil value)", "attempt to call global 'f'") and print a
  stack traceback.
- Libraries include base, `string` (Lua patterns and `format`), `table`,
  `math`, `io`, `os`, `coroutine`, `package`, `debug`, and LuaJIT's `bit`.
  `xpcall` handlers run at the error, before unwinding.
- Native hosts provide files and subprocesses for `io` and `os`. Portable
  Wasm uses its virtual filesystem, and subprocesses require a host process
  callback. Guest programs have a restricted set of libraries.

## Not implemented yet

- Dynamic source loading (`load`, `loadstring`, `loadfile`, `dofile` and
  Lua files discovered through `package.path` at run time), `string.dump`
  and stock Lua 5.1 binary chunks.
- Weak table collection, `newproxy`, userdata finalizers and debug hooks.
- LuaJIT’s `ffi` and `jit` libraries and Nelua/Luau-style type annotations.
