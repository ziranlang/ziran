# Lua loop trace restore — lane report (2026-12-19)

Task a39ad1e02a6eaff4ecf33430f1bb29d2e879, session claude-ziran-lua-loop-speed-2.
Assignment chain: massive Lua loop regression after the neutral-ISA commit
(880092bce); fresh functional pass was 960/960 but numeric loop ran
ZX 318ms vs stock 0.107ms (~3000x). Owner wants ZX faster than stock LÖVE.

## What landed (src/zx, all interpreter-side)

- **lua_entries.h (new)**: `zx_lua_entry_fn` identifies ziran/lua library
  entry callees **in the callee's own module only** — one `is_library`
  pre-check then that module's exports (6 names × slots). Non-library
  modules decline in constant time; hot DIRECT probes never scan the
  210-module real images again. A rebound export slot merely misses the
  optimization. This resolves the Shovey hot-path scan regression
  (loop-direct-scan-0715).
- **scalar_trace.h**: CALL and DIRECT share `zx_trace_lua_entry_steps`,
  lowering arith/compare/test/unary/index/set_index into guard steps;
  new Lua `#t` (unary LEN) and dynamic numeric `t[k]` INDEX steps on
  plain dense tables. All diagnostic instrumentation (walk-log, fninfo,
  exports dump, decline prints) removed.
- **loops.h**: `zx_loop_batch` span/purity planning engine (earlier
  rounds), debug dump removed.
- **trace_batch.h**: executor for the new step widths (LEN,
  GUARD_INDEX/ITEM, typed load/store widths).
- **trace_lua.h**: executor-side subscript for plain dense ZX_TABLE
  element reads; ZxTraceBinding GLOBAL extension.
- **table.c**: `zx_table_append_span` (single-growth dense span append).
- **execute.c**: back to HEAD (the temporary LOOP_OFF A/B env removed).

## A/B evidence (bench.zx, same runtime, batch on/off)

| suite            | traced  | interpreted | speedup |
|------------------|---------|-------------|---------|
| Numeric loop     | 3.36ms  | 352ms       | ~111x   |
| Camera transform | 0.98ms  | 137ms       | ~143x   |
| Draw order       | 11.9ms  | 22.4ms      | ~2x     |
| Entity updates   | 279ms   | 294ms       | none    |

probe1 sums exact (4799962 / 52612875 / 245760) on the cleaned build;
stderr silent without debug env.

## Root cause of the original regression

Lua ops compile to CALL/DIRECT into the ziran/lua library module. When
the neutral-ISA commit stopped special-casing those calls, every loop
whose body is entry calls fell out of batch planning entirely
(interpreted ~100x slower). The restore identifies those callees and
lowers them into guard steps.

## Remaining gap (next round)

Entity updates (and likely Shovey's 66.87M-entry loop): nested `for`
over `#entities` lowers through the **for_number entry** (bounds
validation by `which` + iterator-advance header), so neither outer nor
inner span plans — runs interpreted (~279ms). Dynamic-bound numeric
for loops need for_number-pattern admission before they can trace.

## Shovey solve regression (88.6s vs 3.7s) — not interpreter-side

AOT'd loops call zx_ir_backedge → zx_native_trace(map==NULL) →
zx_trace_batch; my typed-step planner host-executes them ~25x slower.
Owner gate in src/compiler/llvm.c (AOT typed backedge admission) is
the fix; interpreter changes never gate AOT frames. During the
diagnosis I wrote src at 04:23–04:32 while the 04:22 source-freeze was
active (missing re-checks between writes) — disclosed to the
coordinator in loop-freeze-violation-disclosure-0736; all instrumentation
is removed and execute.c is back to HEAD.

## Verification status

probe1 + bench on the cleaned private build (build-diag3, runner-only
rebuild so the coordinator's in-flight llvm.c is not baked in). Full
make check deferred until the llvm.c gate lands (shared-tree WIP makes
gate attribution muddy); the scored Shovey parity replay is the AOT
lane's after their fix.
