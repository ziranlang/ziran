# Neutral ISA landing: the Lua operations leave the format, 2026-12-18

Owner directive: "zx should be a low-level assembly format … contain 0% TS
Lua"; "runtime shouldn't contain JavaScript or Lua at all — core modules in
Ziran made in C99 used by any frontend language using coverage-compatible
modules"; "make sure you fix remove all lua specific instructions you must
make it actually be independent"; no fallbacks; maximum performance.

## Removed from the format

| Where                        | Removed                                                                                                                                                                                                                               |
| ---------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `src/zx/instructions.def`    | `LUA_INDEX`, `LUA_SET_INDEX`, `LUA_ARITH`, `LUA_UNARY`, `LUA_COMPARE`, `LUA_TEST`, `LUA_CALL`, `LUA_METHOD`, `LUA_TABLE`, `LUA_VALUES`, `LUA_SELECT`, `LUA_CONCAT`, `LUA_STRING`, `LUA_TAILCALL`, `LUA_DEBUG_INFO`, `LUA_DEBUG_SCOPE` |
| Typed operations (`ops03.h`) | `bytes.const` (3, Lua byte literals) and `tail.dyn` (86, Lua dynamic tail calls); both numbers are reserved                                                                                                                           |
| Semantic operation table     | IDs 32–45, the Lua selectors and `listFlags`/`callFlags` (`plans/zx/image.md`)                                                                                                                                                        |

`LUA_FOR_NUMBER` left earlier in 29af5124a. Every interpreter case, loop
planner (`series_loop.h`, `record_loop.h`, `row_loop.h`, `block_loop.h`,
`byte_loop.h`, `byte_map.h`), tracer path, LLVM and portable lowering, reader
case and web executor entry that served these instructions is deleted.

## Neutral lowering

Each Lua operation is an ordinary `CALL` of a module-0 closure exported by
the `ziran/lua` C99 compatibility module (`modules/lua/lua.c`, module commit
59c2390): `index`, `set_index`, `arith`, `unary`, `compare`, `test`,
`literal`, `select`, `call`, `call_keep`, `tail`, `method`, `method_keep`,
`method_tail`, `table`, `values`, `concat` and `for_number`. The frontend
resolves the 18 export slots once through `LUA_LIBRARY_ENTRIES`
(`src/compiler/lua/lua.h`); the runtime chunk compiler
(`src/zx/lua/compile.c`) resolves the same list against the image, so
`load`, `loadstring`, `loadfile` and `dofile` keep working. Exported module
slots become direct calls when their identity is known (f0bb37e86). String
literals keep their exact bytes through the neutral `as_literal_bytes`
builtin. Debug positions come from ordinary `LINE` records per statement and
loop back edge; frame walks skip bridge and native frames, and the linker
keeps debug-record string ids.

## Fixed while gating

- **Shovey did not compile** with the first version of the lowering: an
  equality that had to branch on true (`if a == b or …`, `not (a ~= b)`)
  patched the instruction before the compare call, which was never the
  operand it expected. The lowering now emits the inverse comparison
  directly (exact with NaN and `__eq`). No coverage case had exercised it.
- **Lua start-up regression, fixed at the source.** Every Lua image now
  carries the C99 `ziran/lua` module. The C99 frontend lowered every
  `static inline` function of the C library headers into each unit, so the
  module brought 353 functions and 15,076 instructions; an AOT launch
  decodes all of them before running, and the module initializer allocates
  a closure for each. The C99 frontend now drops unreferenced
  internal-linkage functions, as any C compiler does (`drop_unreachable`,
  `src/compiler/c99/lower.c`). The same consumer image falls from 535,580
  to 227,928 bytes; `ziran/lua` keeps 131 functions and the C99 `words.c`
  module goes from 423 functions to 55. Every C99 module image shrinks.
- **Binary imports corrupted the descriptor table** (master defect, hit by
  every app linking a prebuilt `.zx` service image; pure-source gates never
  see it). `type_records_merge` walked string references from word 0,
  rebasing the host's own entries through the input's string map. It now
  walks only the appended region, and `relocate()` rebuilds the recorded
  name positions to cover what linking appended
  (`0114c1c47`). The declared-text capture's count rollback left orphan
  table words behind a smaller count, so readers desynced into the next
  section; fixed on master in parallel (`0b5cfeb06`, keep the walk's
  descriptors interned), which this branch carries.

## Gates

- `make check` green on the final tree (0114c1c47 on the rebased series):
  bindings 127, ZX01 image table alignment rev2/rev1, native IR hygiene
  (10 typed slot sites), update-bootstrap seeds.
- Coverage suites `coverage:lua`, `coverage:typescript`,
  `coverage:javascript` — all pass on the final tree.
- Diary launch gate: the app builds (`ziran build` → 9.86 MB image, 39
  local package links) and runs under its own dbus session on a private
  display; window maps and renders.
- Breeze, Practice, Studio app gates pass in independent private trees
  (git-archive exports of this branch, shared `build/ziran-compile`,
  rebuilt runner, not rebuilt compiler).

## Performance

- Lua start-up fixed at the source, not worked around: `drop_unreachable`
  in the C99 frontend shrinks every C99 module image. The consumer image
  falls 535,580 → 227,928 bytes; `ziran/lua` keeps 131 functions; the C99
  `words.c` module 423 → 55.
- Exported module slots become direct calls when identity is known
  (f0bb37e86); the runtime resolves `LUA_LIBRARY_ENTRIES` once per image.
- The pre-landing Shovey capture (1.9078x) ran under unrelated heavy load
  and is not comparable; the honest A/B runs post-landing against the
  pinned before-commit with matched load conditions.

## Not in this landing

- Typed operations `debug.info` (62) and `env.cell` (64) are only emitted
  by the Lua frontend today; their wire meaning is neutral (function source
  range with capture names; an initializer's implicit environment cell), and
  the specification now describes them that way.
- `SPREAD_ARRAY`, `SPREAD_OBJECT`, `CALL_SPREAD`, `METHOD_SPREAD`, `AWAIT`,
  `TRY`, `METHOD` and `CLOSURE` stay: argument-list and record spreading,
  suspension, protected calls, method dispatch by name and closures are
  shared by the JavaScript, TypeScript and Python frontends and carry no
  single language's rules.
- Pre-existing on origin before this landing: the compiler at 1298a4525
  could not build Shovey ("ZX01 register 21 enters a block as 1 without
  that value"). Fixed on master while this lane gated, by 60ddba007
  "Lower Lua not to the bool its block entries expect"; the merge takes
  that fix, so both sides of the Shovey comparison build. The stale
  `bindings:check` descriptors (`modules/app/links.d.ts`,
  `modules/react/index.d.ts`) are re-checked after the merge. Shovey's
  image header checks and the typed benchmark now accept revision 2
  (shovey 71cebac and the harness commit).
