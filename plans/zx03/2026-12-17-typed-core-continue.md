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

## Still queued (charter order)

2. Suite environment gaps: libgsf via module system or owner admin popup;
   private null audio sink; LuaJIT oracle.
3. Fresh full162 campaign under bench.lock (CPU31) + composed report.
4. Diagnose and fix SVD/lyon/tinyexpr aborts.

## Blockers / notes

- /mnt/storage below the 100 GiB desktop_run build reserve (99.4–99.6 GiB);
  background wait armed; the Lua lane is reserve-blocked too. ~1.5 GB of this
  lane's regenerable scratch already deleted.
- No reachable Breeze managed session for task `5ff088dab...` — the
  builds-restored relay could not be delivered directly; `agent_feedback`
  alias `harmony` misroutes to Aurea sessions (one harmless internal-coordination
  copy landed there).
