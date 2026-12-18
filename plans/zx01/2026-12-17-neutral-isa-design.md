# Neutral ISA: removing every LUA_* and JS-shaped instruction

Lane: claude-ziran-neutral-isa-no-lua-ops, task c31d02a3. Owner, verbatim: "o make
sury ou fix remaz all luea scpefic intsuricotns you must make it acutaly be inpdenednt".
The architecture is the owner-approved plans/2026-12-17-zx-runtime-without-js-lua.md:
language semantics live in C99 compatibility modules reached through neutral
instructions; the compiler lowers to neutral typed ops where inference proves types.
29af5124a (LUA_FOR_NUMBER) is the pattern for every site.

## Removed instructions

LUA_INDEX 32, LUA_SET_INDEX 33, LUA_ARITH 34, LUA_UNARY 35, LUA_COMPARE 36,
LUA_TEST 37, LUA_CALL 38, LUA_METHOD 39, LUA_TABLE 40, LUA_VALUES 41,
LUA_SELECT 42, LUA_CONCAT 45, LUA_STRING 47, LUA_TAILCALL 49, LUA_DEBUG_INFO 51,
LUA_DEBUG_SCOPE 52, SPREAD_ARRAY 70, SPREAD_OBJECT 71, CALL_SPREAD 72,
METHOD_SPREAD 73. Numbers of surviving instructions stay exactly as they are
(gaps are reserved), so images that use none of the removed ops still load.

Kept after review: AWAIT, TRY, METHOD, CLOSURE, ARGUMENT, VARARGS, LINE, CLEAR,
GUARDED, DIRECT, I32, TYPED — all engine-neutral machinery. The spec table
(plans/zx/image.md) keeps debug.info 62, debug.scope 63, env.cell 64 and
tail.dyn 86 as neutral graph ops; ZX01 loses the LUA_DEBUG_* forms and Main's
rule holds: debug information never changes register counts (the read03.h:1236
register growth disappears with the op). The Locations table stays the debug
home, to be built with the load lane through Main.

## Engine primitives (Stage 1, purely additive)

The ziran/lua module holds the semantics; the engine keeps only neutral
machinery. New builtin ids append after ZX_BUILTIN_MAPPING (existing ids frozen
per the image spec). Each wraps an existing engine function:

| id | wraps | notes |
| --- | --- | --- |
| table_new | zx_table | raw ZX_TABLE construction |
| table_get / table_set | zx_table_get / zx_table_set | raw; no length convenience, no text coercion |
| table_length / table_meta / table_set_meta | zx_table_length / zx_table_metatable / zx_table_set_metatable | |
| value_meta / value_set_meta | zx_lua_metatable / zx_lua_set_metatable | shared storage with the engine stdlib until that lane moves it |
| same | zx_lua_raw_equal | null equals void; string content; heap identity |
| is_pack / pack | ZX_HEAP_PACK machinery | pack returns a copy (empty-pack cache) |
| bytes / text | zx_lua_bytes / zx_lua_text | string mark normalization |
| bytes_string | zx_heap_value(ZX_STRING) | build a byte string from byte values |
| tail | ZX_HEAP_TAIL request build | frame replacement stays engine machinery |
| invoke | zx_call_values | raw result, packs intact (KEEP) |
| id | heap pointer identity | "table: 0x" tostring |
| is_closure | heap->builtin check | argument conversions, tail C-function rule |
| call_receiver | zx_call_receiver | ZX prototype methods from Lua |
| parameter_type | ZxFunction.parameters | argument conversion; 0 beyond arity |
| value_type | ZxValue.type | numeric type tests |

Guest wrappers land in src/compiler/c99/include/ziran_value.h with emit cases in
src/compiler/c99/lower.c. ziran/javascript does not exist yet; Stage E creates it
for the spread entries and swaps the c99 callback helpers (HELPER_VALUE_FORWARD
and HELPER_VALUE_CALLBACK use CALL_SPREAD/SPREAD_ARRAY today) onto the neutral
invoke machinery.

## Module entries (Stage 1, modules/lua/lua.c)

Ported from src/zx/lua.c semantics over those primitives: index, set_index,
arith, unary, compare, test, concat, literal, table, values, select, call,
call_keep, tail, method, method_keep. Variadic entries use the zxv_bind pattern
(numpy precedent). Describe names become text arguments (empty string when the
instruction carried UINT32_MAX) interned once as module slots, so error text
stays byte-identical. Number formatting (%.14g, "nan"/"-nan"/"inf") becomes a
portable C99 generator: the module cannot call snprintf. Equality keeps today's
rule: same-mark strings by identity, mixed marks by content, tables by identity
unless __eq agrees on both sides.

## Lowering (Stage 2, src/compiler/lua/*)

Every removed-op site emits GLOBAL_GET(library, entry slot) plus a plain CALL
(plain CALL already extracts first-of-pack; KEEP variants use the *_keep
entries). Trailing packs expand inside the entries, matching today's
ZX_LUA_EXPAND. load_for_number becomes unconditional library loading with
frontend_find over the full entry list (src/compiler/lua/modules.c). The
environment capture, VARARGS prologue and LINE stay as they are.

## Typed paths and runtime (Stage 3)

zx03.c re-keys the numeric fast paths onto the new shapes: a CALL whose callee
slot the frontend registers (module index, slot, role table plumbed from the Lua
frontend) folds to the same typed V3 ops under the same l->numbers/l->typed
proofs (WORD_IMUL precedent). TAIL_DYN lowering keys on the tail entry's shape.
llvm.c, execute.c and the speculation loops (loops.h, row_loop.h, record_loop.h
and friends) re-key onto CALL shapes. Unproved sites cost one closure call into
a module entry instead of a direct intrinsic call; proved sites are unchanged.
The typed A/B harness (work/neutral-isa/before-typed.json, baseline at
4eed8de2f) and Alpha cleverwasm/Shovey runs measure the difference.

## Removal (Stage 4)

instructions.def, read03.h decode, zx03.c, llvm.c, execute.c, dump.c, reload.c,
link_strings.h, value_flow.h, word_flow.h, opcodes.ts, web execution/runtime/
compile, guest.c. Old images using removed ops fail with a clean unknown-
instruction error; the zx01-republish lane rebuilds packages. scripts/site_zx.py
regenerates the /zx table; the spec figure comes from the same source.

## Order

Stage 1 (primitives + entries) and Stage 2 (frontend) land first — both keep
every save compiling and coverage green with the old ops still present. Stage 3
retargets the runtime, Stage 4 deletes. Stage 5 (spreads) coordinates with
claude-ziran-ts-typed-compile because src/compiler/lower.c is their file and the
spread sites sit in call lowering they are reworking.

## Baselines (2026-12-17, work/neutral-isa)

coverage:lua 271/271 in 35 s at 4eed8de2f. Typed harness self-measure
(before-typed.json): consumer aot 3.47 ms, fixture portable 129.7 ms, fixture
aot 66.9 ms, effects portable 46.9 ms, effects aot 34.3 ms, host portable
56.2 ms; run-to-run noise about 0.5%. Alpha baselines for cleverwasm fixed65 and
Shovey capture before Stage 2 flips emission.
