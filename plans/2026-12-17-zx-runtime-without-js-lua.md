# ZX runtime without JavaScript or Lua

Owner: the runtime contains no JavaScript or Lua. Language behaviour lives in
C99 core and compatibility modules that any frontend can use. ZX is typed, and
dynamic frontends infer types (2026-12-17). This plan is owned by the runtime lane.

## Landed

| Area | Commit | Shared core |
| --- | --- | --- |
| Unicode casing, RegExp code points, CSS uppercase | 6131ea2c1 | text `case.h` |
| Lua byte patterns, Lua PRNG | 3243e468e | text `pattern.h`, math `random.h` |
| BigInt / Python int / Temporal limbs | fa13112a7 | math `bigint.h` |
| Date and Temporal day numbers | e5fa6390a | time `gregorian.h` |
| Date local wall clocks (DST folds and gaps) | 344c4d49b | time `zone.h` |
| Float16 conversion | 4c9aa73cd | bytes `ieee754.h` |
| Shortest number digits | 0548e5833 | math `digits.h` |
| JSON lexing | 70374105b | json `lex.h` |
| Fiber switcher out of `src/zx/lua` | 91422631d, d0789f3cf | — |
| Wasm C executor async | 5a753160a | — |
| Lua wire ops renamed to neutral names | 44a13f44d | — |
| No TypeScript types in image exports | 952d3d399 | — |
| One evolving spec with figures | 8356fb033, 412a8106f | — |
| Bulk zxv string and array primitives | 8596fef0e | header `ziran_value.h` |
| One shared decoder for native provider and ZX builds | 24a7ed226 | header `ziran_value.h` |

The gate on the current tree is green: make check, coverage:javascript
256/256 (sampled), coverage:lua 271/271, coverage:typescript 2144/2144 and
module-library evidence 244/244.

## Design for the remaining language code

- Compatibility modules (`ziran/javascript`, `ziran/lua`) are zxv C99
  compiled into ZX bodies, so every host runs them and the runtime keeps no
  language library.
- Frontends add implicit imports of the module entries an image uses, the
  same way the Python frontend's `dependencies[]` table emits
  `import * as $x from '<root>/modules/<pkg>/<file>.c'`. The engine names
  no library.
- No guards and no slow paths. A site is typed when inference proves it (the
  type-inference lane emits typed ops) and otherwise calls the module. Each
  frontend function is announced to that lane before it is edited.
- Removed intrinsic selectors and builtin ids fail old images at decode with
  a named error, with no legacy reader. Opcode changes are agreed with the
  typed-core lane.

## Neutral engine math versus JavaScript Math

The C99 frontend lowers `sin`, `pow` and the other libm calls to the same
builtin ids as JavaScript `Math`. Those numeric operations are neutral and
stay in the engine as number-only operations (later typed f64 ops). The
JavaScript part is `ToNumber` with its `valueOf` and `Symbol.toPrimitive`
calls, `Math.round` rounding, variadic `max`/`min`/`hypot` with NaN and
signed-zero rules, `clz32`/`imul`/`fround`/`f16round` coercions and
`Math.random`. Today `property_number` performs that coercion inside the
engine. The Math slice:

1. Add a `math` entry to `ziran/javascript` with the coercing `Math` object.
2. TS frontend: a call with statically `number` arguments uses the neutral
   operation; any other argument type calls the module entry.
3. Engine math builtins accept numbers only, and the coercion leaves value.c.

## Boundary (main, 2026-12-17)

The runtime keeps only a language-neutral dynamic object model: values,
property maps, prototype chains, closures, exceptions, the scheduler and the
typed core. Every JavaScript-specific rule moves into `ziran/javascript` over
neutral zxv primitives: ToNumber/ToPrimitive, operator semantics, abstract
equality, typeof, descriptors/getters/setters, Proxy, array-length exotics
and the builtins. The zxv API grows neutral primitives (type tests, raw
get/set, symbol keys, call with receiver). Its JavaScript-flavoured entries
(`zxv_to_string`, `zxv_typeof`, `zxv_get` with getters) move behind the module
last, because every remaining builtin still uses them. Bulk primitives come
first: a string from bytes and an array from bytes without per-unit loops.
Without them a C99 codec cannot beat a ZX loop. The frame lane measured the
bytes hex codec per 32 KiB at 20.6 ms encode and 12 ms decode in ZX against
0.15 ms and 0.2 ms native.

## Performance sequencing

Compatibility modules run as ZX bodies compiled from C99. Families that are
hot in apps, such as JSON.parse, string and array methods, Date and Math, run
as native C today. They move only when the C99 → ZX → native path measures
within noise of the current native code for that family, timed under the
lock on Alpha. Cold families move first, or with an extracted neutral core,
while the typed-core and type-inference lanes close the gap:
Temporal, Atomics, Intl locale tables (into a neutral i18n core), the Date
class surface, and BigInt object methods. Math's neutral numeric operations
stay engine operations (the C99 frontend shares them). Only its coercion
moves, and a statically typed call keeps the direct operation.

## Order for the JavaScript families

Math → JSON → Date/Temporal → BigInt → typed arrays/DataView/Atomics → Intl
(locale tables into a neutral i18n core) → Promise (the job scheduler stays
a neutral runtime facility) → RegExp adapter (after PCRE2) →
String/Array/Object/Reflect/Proxy/Symbol/collections/iterators →
BINARY/UNARY/METHOD/SPREAD_* last.

Gates per family: make check, coverage:javascript, coverage:typescript,
node differentials, Breeze and Practice running, and core benchmarks under
the timing lock on Alpha.

## Other owners

- Lua stdlib and `LUA_*` removal, plus Python numerics: the Lua helper
  (claude-ziran-lua-c99-compatibility).
- PCRE2 as a portable core on every target (the Android RegExp crash):
  claude-ziran-portable-regexp-pcre2-core.
- Type inference and typed ops: claude-ziran-zx-type-inference-dynamic-frontends.
- After the extraction: lower async functions and coroutines to state
  machines in the frontends and drop Asyncify from the Wasm C executor
  (Asyncify costs +48% wasm and about 1.9× on recursion).
