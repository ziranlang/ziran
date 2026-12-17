# ZX typed-core continue — 2026-12-17

Session `glm-ziran-zx-typed-core-continue`, task `1af3f200d7b0f4dd6e91ef587b3fa9a8e2a4`.

## Done this session

- App images build again with a fresh compiler from the shared tree: Diary 12.3 MB,
  Breeze 63.1 MB, Practice 45.7 MB, Printing 4.1 MB, all exit 0.
  The inference lane's precise typed-flow mode stays in the tree; no back-out.
- Evidence report on the remaining repro failure sent to the inference lane
  (`claude-ziran-zx-type-inference-dynamic-frontends-2`, task `fdfcc304...`).
- Committed and pushed (own hunks only, Waozi author, no AI trailer):
  - `60b1467dd` Restore zx03 typed parameter and result signatures on decode
    — read03.h signature restore ONLY. A foreign hunk (removal of the
    `ZX_OP_LUA_FOR_NUMBER` `a[2] < 3` decode validation) was excluded from the
    staged commit and left in the worktree for its owner (Lua lane, in flight).
  - `f0db4ea55` Adapt zxv host calls to proved packed numeric bindings
    — `src/zx/function_members.h` `zx_call_binding` + `tests/benchmarks/cleverwasm/`
    (budget.py, test_budget.py, zx-host.c; test_budget 5 tests OK rerun before commit).
  - Pushed `65d3cdfb9..f0db4ea55` → `git.waozi.xyz/ziran/ziran` master; CI not checked yet.

## Pending: decoded-body ARGUMENT fix (hold until the inference lane lands zx03.c)

Coordination agreed with the inference lane: they land typed-flow work first
(promote_locals, precise entry types, typed-parameter/signature plumbing in
zx03.c/value_flow.h/lower.c/modules.c/inline_number.h); I apply the bridge after
their commit. They will report their commit id to this task.

Root cause isolated (decoded `__zxv_decode_utf8`, repro work/infer/c):

- pc0 `ARGUMENT [0,0]` materializes param 0 into register 0. The ARGUMENT case
  (zx03.c ~1654) boxes non-dyn params: `v = EMIT(BOX, DYN, a[1])`, and the common
  tail clears the entry state that `record_type(l, i, parameter(f, i))` (zx03.c
  ~1264) had established. The linear body later does `MOVE [4,0]` and
  `TYPED_LOAD [5,0,4]` reads reg 4 as V3_I32 → "register 4 holds type 0, not 4".
- MOVE (zx03.c ~1496) and read_value already propagate/box typed values, and
  `typed_parameter()` + `parameter()` already return exact V3 types for decoded
  signatures. The single missing piece:

```c
/* inside case ZX_OP_ARGUMENT, after the existing pack/arity guard */
uint32_t typed = typed_parameter(f, a[1]);
if (typed) {
  write_typed(l, a[0], a[1], typed); /* raw argument node, exact type */
  continue;
}
```

  placed before the precise-bool branch. This mirrors `I32_ARGUMENT`
  (write_typed with `typed_parameter`) and keeps dynamic reads working because
  read_value boxes F64/BOOL/I32 typed registers back down. The ARRAY-defined
  register seen in the dump (pc30 `ARRAY [4]`) is a call-argument shuffle
  (pc36–38 move it to regs 18/20); the load address is genuinely the parameter.

## Resolved this afternoon (was "Pending: precise typed-flow breaks valid streams")

All three faces closed on the merged tree (my commit 450b367ca + the
inference lane's in-tree edge_words edits):

1. Decoded C repro passes: work/typed-continue/repro, encode lib.c →
   lib.zx, `ziran-compile run main.c` prints 66, exit 0. The actual root
   causes were (a) decoded typed parameters materialized as ARGUMENT lost
   their exact type (fixed: raw exact-typed write_typed), and (b) the
   image signature dedup compared only dynamic parameter kinds, so two
   functions shared a signature while entry blocks wrote different exact
   types — the loader rejected the image ("incorrect argument type").
   Fixed by comparing typed_parameter members during dedup. Commit
   450b367ca "Keep decoded typed parameters exact through zx03 lowering
   and encode", pushed to master (CI not checked yet).
2. studio.tsx (waozi/website/desktop) builds exit 0; the "register 508
   enters a block as 7" failure is gone on the merged tree.
3. Breeze 62.3 MB / Practice 45.3 MB / Diary 11.9 MB all build exit 0
   with --target zx01. The flow_edge segfault did not reproduce on the
   merged tree (the lane's unconditional edge_words covers the stale-id
   push). No precise strict-error or flow_edge change was needed.

Post-rename app-build notes: app projects vendor prebuilt package
images under modules/ziran/ that carry the old ZX04 magic; refresh them
from module sources (websocket, math) or local-link the module. Website
desktop and practice now link ziran modules locally to dodge stale
published pins. Diary/practice vendored images refreshed; their local
toml files gained ziran/websocket (+ ziran/math, website also ui/scroll/
text/time/host).

## Note on in-tree edits

The inference lane's uncommitted edits in zx03.c (unconditional edge_words
allocation, entry_types guard removal in transfer) were in the worktree
while I verified and remain unstaged for their owner. My commit contains
only my three hunks. Temporary debug instrumentation (ZX03_DEBUG prints,
dbg_pc) was removed before the commit; the tree is clean of it.

## Image-size work (main assignment, 2026-12-17 evening)

Owner asked why images are huge (Breeze 62.3 MB, Diary 11.9 MB). Findings
per item, all verified on the tree, gates green:

1. **Debug-only data**: nothing to strip for the four apps. TSX and C99
   frontends emit no debug ops — binding names (V3_DEBUG_SCOPE) and source
   paths only exist on Lua-decoded images. V3_LINE stays: it is already the
   compact file:line mechanism error reporting needs. No release/debug
   switch was added because there is no debug-only payload to gate.
2. **Whole-image dead code** (commit `1aa87c1ca`, pushed): implemented and
   sound — roots are entry/view/root init; a library module is live only
   when reachable code touches its slots (GLOBAL_GET/SET); DIRECT is a call
   edge; CLOSURE/LUA_CALL immediates escape. Yield measured on the real
   apps: Diary dropped 1 function and 1 module of 10,970/210 (~1.7 KB).
   The images carry essentially no dead code: every linked module is
   imported and read by reachable code, and the runtime eagerly runs every
   live module's initializer, which constructs its full export surface.
   Strict-mode measurement (entry/view/root only): 29 of 10,970 Diary
   functions are the app's own — the rest is reachable through module
   slot reads, so trimming further needs a host-visible export manifest,
   which changes what hosts may call (owner call, not done).
3. **Font subsetting**: Breeze's ~2 MB font is an app resource; subsetting
   needs build-time font tooling (charset scan + subset), not an encode
   change. Left as a follow-up for the owner to place.
4. **Dyn vs typed code size**: paired by name on Breeze, typed functions
   are currently BIGGER (527 pairs: 3.70 MB typed vs 1.54 MB dyn). The
   lever with real megabytes is compact typed-op emission in the inference
   lane's lowering, not dead code.

Per-app sizes with the private canonical compiler (`--target zx01`, all
exit 0; make check green from BUILD_DIR=work/typed-continue/build):
Breeze 62,360,492; Practice 45,296,232; Diary 11,916,196; Studio 4,635,656
(first Studio zx01 measurement). Sizes move within ±0.03% of the pre-prune
builds — the mass is reachable code, all-by-value string tables (~1.35 MB
text on Diary, most of it referenced) and resources (41.4 MB of Practice
packs in Breeze, already routed via the Android lane).

Note: the private-check flow needs the private compiler built first
(`make BUILD_DIR=work/typed-continue/build <targets>`) because the npm
check chain uses the `./ziran` wrapper, which reads $BUILD_DIR.

## Still queued (charter order)

2. Suite environment gaps: libgsf via module system or owner admin popup;
   private null audio sink; LuaJIT oracle.
3. Diagnose and fix SVD/lyon/tinyexpr aborts.
   (full162 campaign moved to agy-ziran-benchmarks-full-and-gui per main's
   coordination 2026-12-17; coordinate with that lane on bench.lock.)

## Blockers / notes

- Storage reserve cleared (158 GiB free on /mnt/storage at 16:25).
- No reachable Breeze managed session for task `5ff088dab...` — the
  builds-restored relay could not be delivered directly; `agent_feedback`
  alias `harmony` misroutes to Aurea sessions (one harmless internal-coordination
  copy landed there).
