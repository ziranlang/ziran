# Checked TypeScript sources

Use Node 22.18 or newer and `npm ci` to install the pinned TypeScript 6 parser
and checker. Node runs the maintained compiler TypeScript directly. Only web
builds generate JavaScript; that output is written under `build/` by default.

```
./ziran check examples/greetings/main.ts
./ziran run examples/greetings/main.ts
./ziran build examples/greetings/functions.ts -o build/functions.zx
./ziran build build/functions.zx --target native -o build/functions
./ziran build examples/two-counters/main.tsx --target native -o build/counters
./ziran build examples/two-counters/main.tsx --target web -o build/counters-web
```

Serve web output over HTTP. Its runtime needs a browser, not Node or npm.
Building a library as a native executable initializes it and exits; exports
are available for reuse through the ZX image and the C embedding API.

## Supported source constructs

- Static relative TypeScript/TSX imports and `.zx` imports with a `.zx.d.ts`
  companion. Named exports and default values. Dependency initialization is
  ordered; cyclic initialization and external package runtimes are rejected.
- `const`, `let`, typed parameters, return types, interfaces, aliases and
  destructured parameters/bindings. Types are checked before code generation.
- Functions, closures, recursion, default/optional parameters, local mutation,
  `if`, conditional expressions, `while`, and `for` loops.
- Numbers, booleans, strings, null, undefined, arrays and record objects.
  Arithmetic uses doubles, including fractional division, NaN and infinities.
  Strict equality, comparisons, short-circuit and nullish operators work.
- String templates, indexing, `length`, `charAt`, `charCodeAt`, `slice`,
  `indexOf`, `includes` and primitive `toString`.
- Array indexing, `length`, `push`, `map`; record field reads/writes.
- `String`, `Math.floor/ceil/trunc/abs/sqrt/min/max`.
- `print`, `today`, `signal` from `ziran`.
- Function components, intrinsic TSX nodes, conditional/dynamic child values,
  explicit inline styles and zero-argument `onClick` handlers.

Unsupported features fail explicitly: `var`, classes, async/await, generators,
exceptions, loose equality/coercive arithmetic, arbitrary standard-library
methods, spreads, sparse arrays, user-defined generic functions, optional
chaining, module re-exports and stylesheet imports. The API is deliberately
smaller than a JavaScript engine; declarations do not add implementations.

The native UI reuses the existing renderer's layout and control limitations:
form controls are not editable and image/media decoding is not implemented.
Use `array.map` for repeated children. Do not use the scene compiler's custom
`each` element or app-specific hooks in checked sources.

The two-counter folder retains `host.tsx`/`ziran.toml` for the existing packaged
scene example; `main.tsx` and `counter.tsx` exercise the checked module compiler.
