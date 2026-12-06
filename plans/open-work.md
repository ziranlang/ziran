# Open work

The active goal is the [four-app reduction](four-app-reduction.md): preserve
Shovey, Inner Breeze, Terminal and Jungle while deleting unused Ziran and
Kryon surfaces. Older language-completeness, self-hosting, converter,
new-platform and benchmark campaigns are no longer active maintenance goals.
The owner's replacement project is outside this work.

## Reduction

- Retire `go2zi` and Go output, their tests, converter-only standard modules,
  bootstrap seeds and distribution/build consumers together. Preserve the
  shared checkout's existing callback edits until their owning work is
  reconciled. Remove Kryon's Go-library checks and Inner Breeze's Go
  conformance lane with the backend.
- Keep only the TSX input subset the retained apps need. Retire it when app
  migrations remove its callers; do not rewrite the old UI wholesale merely
  to delete the frontend. Dependency sizes and boundaries are in the plan.
- Trace native and transitive callers of the 52 candidate Kryon TSX exports;
  remove unused widgets through the codec generator, dispatch, module/export
  lists, examples and dedicated tests as one coherent change.
- Retire unused Kryon hosts and scaffolds after checking the four app build
  routes. Preserve their desktop, Android and web behavior and existing data.
- Trace standalone native/Wasm publication, semantic-edit and inspection
  tools, research/proof-model tooling and benchmark drivers against retained
  app/build callers. Remove independent unused tools without deleting shared
  native lowering, verification, compile-time execution or app-used laws.
- Verify affected app entry points and packaged modules against changed live
  dependencies; a build using an older compiler pin does not establish that.
  Update pins through package commands after upstream milestones are pushed.
- Resolve the current TSX integration failures before updating those app pins:
  Shovey and Jungle's desktop source checks reject incomplete native props;
  Jungle also rejects writes to imported state. Terminal's native build stops
  on props, native reference/nullability and bigint-index errors. Breeze's
  complete source check passes with the current compiler, but its artifacts,
  packaged apps and runtime behavior still need verification.
- Reconcile the pre-existing checker/linker edits with their bootstrap seeds.
  `make check-bootstrap` currently reports mismatches for `check_statement`,
  `check_expr` and `zx_link`; do not regenerate those seeds into the reduction
  milestone while their source ownership remains unresolved.

## Existing correctness boundaries to assess against retained apps

These remain unresolved; they are not authorization for new feature campaigns.

- Checked indirect C calls on AArch64 and ARMv7 stop at
  `assembly.gap.checked-indirect-c-abi`; see `machine_lower.zi` and
  `tests/assembly_cases.zi`. Keep the diagnostic unless an app requires the
  missing ABI path.
- ARM direct ELF images are static and in-memory ARM execution cannot call
  general foreign C functions. Keep that explicit boundary while validating
  Android package execution.
- Concurrent checked-slot creation on two ARM threads lacks the x86-64 lock;
  assess actual app usage before a targeted fix.
- Native collection ownership, reentrant callbacks, general host/string
  instructions and other named gaps remain in `ASSEMBLY/gap-policy.md`.
- Record field defaults, generated local procedure declarations/literals in a
  procedure-body `#insert`, compile-time `using Enum`, and contextual enum
  members in compile-time calls/comparisons remain unsupported. Existing
  checks: `tests/native_tsx_cases.zi`, `tests/insert_source_cases.zi`,
  `tests/match.sh`. Extend only for a concrete retained-app need.
- Warm native ZX remains slower than the old TinyCC tier or engine on some
  kernels. Existing evidence remains in `bench/results/` and
  `2026-11-15-native-speed.md`; no new beat-C or universal comparison campaign.
