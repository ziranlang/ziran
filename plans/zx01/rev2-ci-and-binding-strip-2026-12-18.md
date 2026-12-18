# zx01 lane report — rev-2 CI causes and the binding strip wave — 2026-12-18

Session: claude-ziran-zx01-republish (task 07532581e1a650a182e1678279759f2b3f9a)

## Pushed (all gated from the export-m6 clean export)

| Commit | Wave | Gate |
|---|---|---|
| 6fc4cacfb | Accept ZX01 rev 2 in six benchmark harness checks | CI run 7596: check:core passed; red moved to the render blocker |
| 7ae6df81c | Drop stale zxv_export signature arguments from 261 example bindings (1411 calls) | gcc syntax sweep over all 340 binding files; npm run check; sitecheck 18 modules × 6 languages green (http excluded with --offline parity; app blocked upstream) |
| 998bfbb34 | Re-pin the app example package fdc5ccb → dc6be8bb | ziran update green, clean snapshot, lock rewritten in export |
| c2e77c680 | zxpm/manifest accept ZX01 rev-2 image headers | tools/packages e2e green ("all checks passed") |

## CI causes found and attributed

- core.yml (7593/7596): check:core = harness rev-1 header checks → fixed by 6fc4cacfb; the
  remaining red is the site render: `Unresolved export app/links.installedLinksEndpoints`
  (dc6be8bb links.d.ts declares `any`; site_core_api.mjs:173 throws on `any`) — TS lane.
- package.yml (7594/7598): zxpm check_image_header pinned revision==1 → fixed by c2e77c680
  (run 7602 passed the header layer, proving the fix). 7602 then failed at the next layer:
  sibling pin alignment — 56 packages, 8 stale dependency pins (bytes, formula, math, process,
  python, react, text, ui), each pinned at its pre-"Regenerate views from revision 2
  descriptors" commit; the superproject gitlinks sit on the regenerate-views children.
  Fixing requires new commits in every module whose manifest pins any of the 8 (and every
  module that pins those, to fixpoint), so the wave is part of the gen-29 republish: a green
  package.yml cohort run advances the registry (publish step runs on every green run), so the
  re-pin wave and gen-29 land together, after the compiler table fix, per routing.
- windows.yml (7595/7599): same error class as the app example — `ZX01 invalid table index` —
  reproduced on Linux via `build/ziran-compile build examples/core/app/main.ts` (byte 12004,
  deterministic, image emptied; compile self-verification rejects the writer's own image).
  Compiler-realm; the a294be8d5 initializer fix did not change it.
- app example: the fdc5ccb pin carried zxv_types-era sources uncompilable at tip → re-pinned
  (998bfbb34). With the dc6be8bb pin, the dependency chain still fails at the ziran/rpc prebuilt
  image ("carries no type descriptor; rebuild the library with a current compiler") and the app
  image table bug — both compiler/module-realm.
- Registry: gen-28 publish = run 7556 success at 3586ec632; later package runs failed; registry
  index unchanged since (nothing published).

## Open items (not this lane's)

- Compiler table bug repro: `ziran-compile build main.ts` in examples/core/app at c2e77c680.
- Render `any`: dc6be8bb links.d.ts:12 installedLinksEndpoints — regenerating the typed view
  (fdc5ccb had it) unblocks the site:core render and then core.yml's site step.
- gen-29 republish of every package at revision 2 once the table fix lands (coordinator routed);
  first step is the sibling re-pin wave: for every module, set every sibling dep pin to the
  current gitlink sha (8 stale: bytes formula math process python react text ui), commit each
  touched module, bump gitlinks to fixpoint, then cohort build + publish and byte-for-byte
  registry verification; the app example lock re-pins to the new modules/app sha afterwards.
- Evidence waves (python-libs 401 files, module-libraries main.ts no-new variants) — unblocked
  by the 2-arg ABI; next lane work.
