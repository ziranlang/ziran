# TS typed compile — 2026-12-17

Session switch chain `claude-ziran-zx-type-inference-dynamic-frontends-2` →
`glm-ziran-ts-typed-compile` (quota death) → this session, task
`fa85d79e9d2c20f3b4b8b0b9ddb84fe30b27`. Stabilization plus the first
declared-type step are landed.

## Stabilization (done, committed and pushed)

Commit `8e4e04739` "Type declared reads and fix entry pruning" (3 files,
own hunks only, Waozi author, no AI trailer; pushed
`f6eb10388..8e4e04739` → git.waozi.xyz master; CI not checked yet):

- `src/compiler/lower.c` — `declared_read()`: a read of a member or element
  whose type comes from a declaration emits `TYPED_UNBOX` F64/BOOL after the
  GET/N_INDEX, starting from the register a typed parameter starts with.
  JS frontend and optional members excluded; inferred types (index
  signatures, record value types) stay dynamic.
- `src/compiler/types.c` — `own_property()` + spread members in object
  literal inference: a spread replaces duplicate properties instead of
  pairing two declarations.
- `src/compiler/zx03.c` — `typed_flow` exempts declared F64/BOOL unboxes
  from word-level demotion (they keep the function precise, matching the
  lower.c change), and `prune_program` no longer treats the entry/view
  fields as function ids.

The prune bug was a real SIGSEGV: entry/view are root-module global slot
indices holding closures (load.c calls `*zx_global(r, root, entry)`), so
seeding `keep[]` from them wrote out of bounds and the compaction remap
rewrote the fields into function ids, corrupting the entry of any image
where pruning dropped a function. Reproduced with a -O0 -g build on
`coverage:typescript` syntax-SourceFile (crash at zx03.c:1968) and a
minimal `const base = 3; const total = base + 0;` case.

## Gates before the push (all green, private BUILD_DIR=work/infer/build)

- `make check` exit 0.
- `coverage:typescript` 2144/2144, `coverage:javascript` 256/256.
- Four app builds exit 0: Diary, Breeze, Practice, Studio
  (`build/cockpit.zx`, first build under this session).
- Studio needed the established stale-index workaround: the published
  package index (generation 25) still serves pre-ZX01 camera/mui/qr/text/ui
  bundles (magic ZX04/ZX02), so `ziran install` fails header validation for
  every studio-style project until the module cohort c8b20f31f actually
  publishes as ZX01. Linked all 13 lock packages to `modules/*` via
  `ziran link` (untracked `ziran.local.toml`, same pattern the other three
  apps already use; committed lock untouched). The publishing action
  belongs to the package-workflow lane, not this lane.

## Coordination

- The typed-core lane's decoded-body ARGUMENT fix (their
  `plans/zx03/2026-12-17-typed-core-continue.md` records the full root cause
  and patch sketch) was holding until zx03.c landed. Their session
  `glm-ziran-zx-typed-core-continue` is no longer live, so the handoff
  message could not be delivered: **commit `8e4e04739`** is the landing
  their fix waits on, recorded here for whoever picks that task up.
- The published-index staleness that blocks studio-style installs is owned
  by the active republish lanes (`claude-ziran-republish-modules-zx01`,
  `claude-ziran-zx01-republish`, module cohort c8b20f31f); no action here.

## Next (charter)

Compile TypeScript from declared types end to end: i32/i64 numbers where
provably integral and in range, strings, booleans, typed records for known
shapes, typed arrays, typed signatures and direct calls; any/unknown stay
explicitly dyn; no guard/deopt fallback. Report typed share per app and
any speed change.
