# Reduce Ziran and Kryon around four applications

The owner has chosen maintenance and deletion ahead of completing the general
language/framework roadmap. Preserve Shovey, Inner Breeze, Terminal and Jungle,
their shared packages, current shipped behavior and existing user data. The
separate replacement project belongs to the owner and is outside this work.

## Required production routes

| App | Source and build evidence | Preserve |
| --- | --- | --- |
| Shovey (`waozixyz/games/shovey`) | `Makefile`, `scripts/build-bundles.py`, `scripts/player.py`, `src/web/game.zi`, native TSX views | ZX game packages, native C hosts, hosted widget bridge, desktop/Android and compiled web game, Entity/profile/billing, saved progress, editor/solver used to maintain the game |
| Inner Breeze (`waozixyz/apps/breeze`) | `Makefile`, `mk/native-objects.mk`, `mk/apps.mk`, `mk/web.mk`, `mk/android.mk`, `mk/windows.mk` | C native host, TSX screens, downloadable ZX apps, web/Android delivery, sync/storage upgrades, practices/audio/figures, existing law gates |
| Terminal (`kryonlabs/terminal`) | `scripts/build.sh`, `scripts/build-zx.sh`, `src/app/app_main.tsx` | Native C desktop host, PTY/parser/screen/input/clipboard, TSX, embeddable pane and existing ZX route |
| Jungle (`waozixyz/learning/jungle`) | `Makefile`, `scenes/packages.mk`, `src/app.tsx`, `tools/build_web.py` | Native C host, ZX scene/game packages, TSX, Android and one compiled WASM web target, audio/AVIF, 3D scenes, narration and saves |

The baseline is the current canonical source, not an old installed binary.
Application pins differ; do not infer compatibility with current Ziran/Kryon
from a successful build using an older pin. Update packages through Ziran's
package commands after upstream milestones are pushed.

The current shared architecture is:

`native .zi + current TSX subset -> checked IR -> C hosts and ZX packages`

The retained core, after apps no longer need the TSX frontend, is:

`native .zi -> checked IR -> C hosts and ZX packages`

The owner specifically identified `go2c`, `go2zi`, `ts2zi` and `zi2ts` for
removal. The Go/C converters and foreign-language exporters can retire
independently. Removing the TSX input frontend requires its screen and adapter
callers to move first; deleting it today would break all four apps. Freeze that
frontend instead of starting a wholesale rewrite of the old stack. Retire it
as app migrations eliminate its callers, without inspecting or directing the
owner's separate replacement project.

Keep the embedded ZX execution paths the hosts invoke, including native code
generation where selected. C-to-Wasm application builds and the standalone
ZX-to-Wasm compiler are distinct routes; use actual consumers to decide which
standalone tools can disappear. Likewise Terminal the application does not
require Kryon's separate terminal-cell application host.

## Retired surfaces

Compiler learning, automatic native-build recording, the offline teacher,
C source conversion (`c2zi`, `c2go`, `go2c`) and TypeScript output (`zi2ts`)
are outside the maintained surface. Keep the existing multiplication idioms,
block layout and leaf-inlining choices directly in their compiler passes,
along with their encoder/optimizer checks. The profiling helper still used
by the retained profiling drivers is independent of learning.

## Remaining removal order

1. **Go conversion and output.** Retire `go2zi`, Go export, their inverse/
   fixpoint frameworks, converter-only standard modules and generated
   bootstrap roots. Trace standard modules before deleting them: the TSX
   input frontend may still need shared runtime support. App runtime build
   recipes inspected so far use C/ZX, not these converters. Inner Breeze's
   Go conformance tests and Kryon's generated Go library are build/test
   consumers that must be removed with the backend; they are not production
   requirements. Temporarily keep the pinned tsgo bridge and API-to-TypeScript
   declarations that the current TSX frontend needs.
2. **Retire TSX after its app callers move.** Preserve the current screens,
   packaged apps and component adapters until their app migrations replace
   them. Do not translate the entire old UI merely to delete the frontend;
   the inventory below makes that an expensive interim project. Once no
   retained TSX caller remains,
   delete `ts2zi`, tsgo, API projection, loader conversion requests, TSX-only
   language support, examples, tests and build/distribution rules together.
3. **Kryon widget catalogue.** Retain actual app/shared-package widgets plus
   native helpers they call. Remove unused TSX exports, native implementations,
   codecs, host dispatch, examples, catalogue metadata, dedicated tests and
   module/export lists together. Regenerate the existing widget codec from its
   source generator; do not hand-trim generated codec functions. Preserve
   public identities of retained widgets and fields in existing packages.
4. **Unused hosts and tooling.** Remove SDL3 experiments, the terminal-cell UI
   host and unrelated scaffolds where no retained app/tool uses them. Preserve
   SDL2/Cairo/Pango, Android, app-used web presentation, image/audio codecs,
   native scene rendering and platform services. Removing a C host does not
   authorize deleting the same app's Android or web behavior.
5. **Standalone codegen and research.** Determine whether direct ELF/PE file
   publication, standalone `zx2wasm`, assembly research, semantic-edit service,
   extra inspection commands and Lean-model tooling have retained app/build
   callers. Remove tools outside that set; keep shared native lowering,
   verification, reflection, compile-time evaluation and `#law` support that
   retained programs actually depend on. No new backend, self-hosting or
   whole-language completeness campaign.
6. **Shrink the remaining build and verification graph.** Keep one build path
   per shipped artifact, core compiler/runtime checks, bootstrap reproducibility
   and app behavior checks. Delete tests for removed features; run every
   retained check. Do not replace product behavior with stubs, fallback hosts
   or simplified app screens. Delete obsolete roadmap claims and catalogue
   documentation with their features.

## Evidence and size boundaries

An initial tracked-source inventory counted 453,971 lines in Ziran and 264,360
in Kryon. These include tests and tracked generated widget code; they exclude
bootstrap C, generated sites, vendor trees and build output. They are a
maintenance inventory, not a measured reduction or a performance claim.

Independent candidate directories before removal:

| Surface | Tracked source lines | Boundary |
| --- | ---: | --- |
| `cmd/go2zi` | 19,620 | General Go conversion; keep tsgo's separate bridge |
| `cmd/c2zi` | 10,804 | C source conversion, not the C exporter |
| `cmd/compiler/go` | 7,732 | Go export; remove its bootstrap/build consumers too |
| `cmd/compiler/ts` | 8,665 | Baseline included the retired exporter; retain TSX request/API declarations |
| `cmd/ts2zi` | 20,631 | Remove after migrating current app screens and adapters |
| Kryon `src/backend/widget_codec.zi` | 8,108 | Generated central bridge; trim schemas and dispatch before deleting imported widgets |

A conservative inventory of maintained TS/TSX folders gives the migration
boundary below. This is not an exact entry-point reachability count: remove
unreached modules before translating them.

| Source | Files | Lines |
| --- | ---: | ---: |
| Shovey | 22 | 3,320 |
| Inner Breeze | 70 | 23,058 |
| Terminal | 7 | 459 |
| Jungle | 42 | 7,693 |
| Entity | 18 | 2,841 |
| Apps | 4 | 596 |
| Habits (packaged by Inner Breeze) | 72 | 19,467 |
| Kryon TSX adapters | 95 | 1,315 |
| **Total** | **330** | **58,749** |

Terminal's entry is a small native-host forwarding wrapper, but its native
host still imports TSX screens; renaming the entry alone would not remove the
frontend dependency. Inner Breeze and its packaged Habits app are the largest
part. Retain their screens and data while concentrating current deletion work
on independent features.

A conservative source scan of the four app production folders plus Entity,
Apps and Habits found 42 directly referenced Kryon TSX exports out of 94.
The other 52 are candidates, not proven dead code: native callers, generated
modules, other transitive packages, host dispatch and build profiles still need
checking. Inner Breeze includes its packaged apps; those are part of its
current behavior and cannot be silently discarded.

Candidate TSX exports with no direct reference in that scan:

`badge`, `avatar`, `keycap`, `layout`, `list_box`, `dialog`, `card`,
`clipped_box`, `chip`, `list_item`, `skeleton`, `empty_state`, `timeline`,
`window_chrome`, `paned_view`, `collapsible`, `reorder`, `countdown`,
`progress_ring`, `confirm_popover`, `guided_tour`, `hover_card`, `sheet`,
`tooltip`, `flow`, `page`, `grid`, `radio`, `selectable`, `color_picker`,
`inline_edit`, `money_field`, `one_time_code`, `scrub_field`,
`shortcut_recorder`, `tag_input`, `hold_button`, `confirm_button`,
`copy_button`, `alert`, `banner`, `breadcrumb`, `button_group`,
`command_palette`, `grid_multi`, `navigation_bar_config`,
`onboarding_checklist`, `toolbar`, `workspace_pager`, `icon`, `paint`,
`sheet_panel`.

## Acceptance before each deletion milestone

- Inspect current callers, shared package imports, generator inputs and build
  rules. Missing direct imports alone are insufficient evidence.
- Build the changed tools from current source, run every retained compiler
  check and `make check-bootstrap`, and run the relevant Kryon behavior/host
  checks. Keep compilation failures explicit.
- Rebuild the affected four-app entry points and packaged modules against the
  changed upstream sources. Preserve storage formats and older user-data
  migrations. Use private displays for GUI checks; Breeze runtime checks stay
  on Alpha as its repository requires.
- Update docs and package pins with the corresponding code. Commit explicit
  owned paths and push verified milestones; releases and installs remain
  separate operations.

Current shared-checkout edits already exist in Go conversion, compiler
checking/linking, Kryon's build, examples and TSX migration. Do not overwrite
those edits to accelerate deletion. The source counts and candidate scan are
analysis evidence; they do not establish that the four apps have been rebuilt
or that all candidate features can already be deleted.
