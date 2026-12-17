# Build-qualified package versions (coordinator decision 2026-12-17)

## Problem
The cohort publisher refuses a staged manifest whose bytes differ from the
immutable manifest already stored under a bare module-commit version. A
compiler change changes compiled bytes for unchanged module commits, so every
package.yml run fails until ~98 module repos gain a new commit. The
coordinator retired that rebump wave: the immutable unit is one BUILD.

## Design
- A published version is `<module-commit>` (legacy, read-only) or
  `<module-commit>+<toolchain-commit>` (81 chars, both 40-hex). The `+` is
  path-safe (Python client percent-encodes it, Gitea decodes it literally,
  curl passes it through).
- `manifest.json` is unchanged: `commit` = module commit, `toolchain.commit`
  = build. The version is derived, so manifest bytes stay deterministic.
- Registry storage and the SDK cache move to the qualified version; old
  bare-commit versions stay readable forever.
- Latest index rows gain an optional `build` (40-hex). New rows always carry
  it; readers tolerate its absence (legacy rows = bare builds). Old binaries
  fail cleanly on new rows via the manifest SHA check.
- Locks (`ziran.lock` format 3, `ziran-packages.lock` format 1) records gain
  `build` when the installed version was qualified; `commit` stays the
  module commit. The lock's `manifest_sha256` keeps pinning exact bytes.
- Pins (`ziran.toml`/`zx-package.json` dependencies) accept `latest`, bare
  commit, or qualified. Bare = exact legacy build; qualified pins the build.
- Immutability: one build id (= one version string) holds one manifest +
  bytes, never replaced. Same build id re-published with different bytes is
  refused (nondeterminism). `reusable_publication` is deleted.
- Pointer forward rules: different module commit → ancestor check (as
  today); same commit + different build → allowed (bytes are content-pinned,
  the cohort additionally pins staged toolchain == core HEAD); same build →
  no-op/refuse.

## Touch points
- `manifest.py`: VERSION_RE, build_id(), split_version().
- `registry.py`: row validation (optional build), pinned_manifest_bytes at
  the row's version + commit/build verification, put_latest_manifests rows
  with build (required from toolchain), docstring.
- `zxpm.py`: build staging dir = build id; resolve_dependency qualified
  pins; publication_dependencies passes build from project locks;
  validate_publication fetches at the resolved version (new param);
  install_publication caches per build id; lock_record adds build;
  command_update versions (pinned/locked/latest rows); upload_publication
  at build ids; ensure_pointer_moves_forward build-aware; publish-group
  snapshot keys include build.
- `cohort.py`: fetch/upload/verify at build ids; delete
  reusable_publication; exact-build determinism refusal; pointer logic
  build-aware; summary prints.
- `packages.c`: package_version() helper (40 or 40+40); validate_requests;
  lock-vs-pin comparison (bare or qualified).
- `package_update.c`: index row build validation; latest() returns the
  qualified version; resolve() accepts qualified; install_package() splits
  version, verifies manifest commit+toolchain, records commit+build;
  install-from-lock fetches qualified; require_version compares builds;
  resolve recursion passes qualified selectors; "installed" line shows the
  build.
- `tests/e2e.py`: LocalRegistry.latest build-aware; staged-dir helper; a
  build-identity section (fake toolchain commits via monkeypatched
  repository_commit) proving: same-commit new build publishes fresh, old
  build stays, latest moves, update locks build, qualified pins work.
- `tools/packages/README.md`: version model.
- Memory note ziran-cohort-publish-immutability.md after landing.

## Gates
`make check` + `python3 tools/packages/tests/{e2e,download,distribution,local_links}.py`.
Then: cohort publish (new builds + print@128b8095b + pcre2@135eeb6e), registry
byte verification, kryon publish, harmony pins, full deploy, preamble check.
