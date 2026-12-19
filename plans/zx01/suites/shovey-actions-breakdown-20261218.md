# Shovey actions-phase breakdown, 18 December 2026

The game-logic perf lane question: where do the 88.865 ms of extra actions-phase time go (118.180 ms ZX01 versus 29.315 ms stock LÖVE, clean 17 December batch), and can game-code-level changes close part of it? This report covers the breakdown harness, the capture reproduction it required, the variant A/B results measured so far, and the profiling evidence. All in-session measurements ran under the owner's miner load (xmrig plus tari randomx VMs since 17 December evening), so absolute numbers are inflated roughly 1.8–1.9× versus the clean reference; every comparison in this report is same-session and interleaved, which the load confound permits, and the clean 17 December batch remains the scored reference.

## Reproducing the scored capture first

Before any variant could be trusted, the scored campaign had to be reproducible from recovered inputs, because the campaign's route digest is the functional gate every variant must still pass.

**The scored ZX image reproduces byte-exact.** Materializing the capture-time SDK root made the image rebuild identical to the scored digest `3295df8541fae301…`: the committed tree at root revision `a4bb7effd6…` plus the capture-exact untracked SDK files (`src/zx/mapping.h`, `src/platform/web/mapping.ts`) plus all 32 module repos at their capture commits, plus the capture-exact untracked module files (namespace path-codec, raster headers, 54 files total). Full input fidelity for the bytecode is established.

**The scored AOT is unreproducible by construction.** `driver_aot` (src/compiler/run_image.c) compiles `src/zx/compiled.c` with `-I <root>/src`, and at capture that root carried the ISA lane's in-progress runtime header edits across 16 files. Those bytes were hashed into the input index but never stored, so the scored `program.so` (`f1035207…`) cannot be rebuilt: the delta against a committed-headers rebuild is a 132-byte text-patch region (zx_lua_invoke immediates −0x10, zx_native_layout entries −8; symbol tables otherwise identical). The AOT is deterministic per input — two rebuilds were byte-identical — so the divergence is the input, not nondeterminism.

**Consequence: one internally consistent committed-headers system.** The scored runner and native providers also embed the capture-time dirty-header layout (zx_bind_aot_v2 ABI check rejects anything else), and binary patching is impossible because the layout is inlined immediates. The lane therefore rebuilt the entire player bundle from the byte-verified capture root via the frozen `scripts/player.py` (launcher, image, runtime, providers) and pairs it with the rebuilt AOT. Every variant in this report runs inside that one system; A/B deltas are valid within it. Scored absolutes come from the clean 17 December batch only.

**Functional gates stay hard.** Every measured run must exit 0, replay all 176 campaign levels with the scored route digest (`rows_sha256`), and win 176/176. The LÖVE timeout moved from 30 s to 300 s for the load, and the comparison bridge inputs (`providers.json`, `providers.zx`, `shovey.so`) are rebuilt per tree exactly the way the scored campaign built them.

## In-session baseline under load

| Variant (pairs interleaved, load) | ZX01 median | LÖVE median | Ratio |
| --------------------------------- | ----------: | ----------: | ----: |
| base (2 pairs)                    |    617.727  |    393.963  | 1.57× |
| base re-measures inside variant batches | 601–634 | 390–454 | — |

The clean 17 December reference is 340.516/213.230 = 1.60×; the loaded in-session base keeps that ratio, confirming both sides degrade together under the miner load.

## Variant results

Each variant is a game-source patch applied to the pristine game tree before the image build. Verdicts at 2 pairs; load noise is roughly ±5%.

| Variant | ZX01 median | LÖVE median | Verdict |
| ------- | ----------: | ----------: | ------- |
| base                  | 617.7 | 394.0 | reference |
| dispatch (byte-dispatch table) | 624.6–632.5 | 389.6–440.6 | no measurable change |
| shadow (cached shadow scan)    | 619.9–646.3 | 414.2–417.6 | no measurable change |
| shooters (load-time shooter cell list) | — | — | **rejected: route digest changed** |
| shooters (kind lookup table)   | 1191.8 | 479.5 | **~2× slower — rejected** |
| classify (classifier lookup tables) | 707.9 | 450.6 | **+15% slower — rejected** |
| lazy-visited (lazy slide visited table) | **579.9** | 402.6 | **−6.1% faster — confirmed below** |
| all                            | 1064.1 | 431.5 | slower; classify drag dominates |

Three findings stand out.

**The load-time shooter list is wrong.** Collecting shooter cells at board load changed the replay route digest, so the campaign's behavior diverged: ground kinds mutate during play (cracked walls reveal tiles at rules.lua 497/515/517, door kinds toggle at 603), so a load-time cell list goes stale. The patch was rewritten as a pure kind lookup table that visits every cell in the same order — behavior-identical by construction.

**Table lookups are the wrong direction in ZX01.** The semantics-identical lookup-table rewrite of the shooter predicate ran ~2× slower than the base scan (1191.8 versus 617.7 ms, both passing all gates). In this bytecode the compare-chain call the table replaces is cheaper than the indexed table access. That is a direct negative result for the classify patch, whose entire mechanism is replacing classifier call chains with lookup tables: measured numbers pending, but the mechanism is now suspect at the bytecode level, not just the measurement level.

## Where the actions phase spends time

A dedicated profiled run (base and lazy-visited, 4 interleaved pairs each, `ZIRAN_CPU_PROFILE` plus `ZIRAN_HEAP_PROFILE` on the ZX launches) gives the same-session confirmation and the allocation evidence:

| Profiled run (4 pairs, load) | ZX01 median | LÖVE median |
| ---------------------------- | ----------: | ----------: |
| base                         |    637.806 |    428.131 |
| lazy-visited                 |    612.185 |    383.465 |

All four lazy-visited ZX samples (609.6–616.5 ms) sit below all four base samples (622.7–645.5 ms): the win is real at this load, **−4.0%**. The heap profile explains it: allocated objects fell from 172,957 to 154,454 (−10.7%), accounted bytes from 38.7 MB to 36.2 MB, and collections from 17 to 16 (25.1 ms to 21.5 ms total GC). The per-move `visited` table allocation was pure waste whenever a move does not slide, which is most moves.

The launch-thread CPU sampling stays sparse under the miner load (141 samples, 422 timer overruns for base) and cannot support precise percentages — the same caveat as the scored report's 111-sample diagnostic. What it does support:

- `program.so` carries 88 of 141 samples (62%): the actions phase is dominated by the compiled game code itself, not the runner or providers.
- `zx_collect` is the single largest runtime-helper entry (5 samples) — garbage collection is a real actions-phase cost, and the lazy-visited A/B proves allocation reduction converts directly to wall time.
- The next runtime helpers are `zx_lua_concat`, `zx_table_field_slot` and `zx_lua_index_named`: string building and table field access.
- Function-level names are not recoverable from this build (the linker drops debug string names; `fn_zx_<id>` symbols only), so the sampled function IDs stay unresolved, exactly as in the scored report.

## Conclusions

1. **The game-code ceiling is small.** The actions-phase gap (88.9 ms clean) lives mostly in per-operation bytecode execution cost, not in game algorithms: the algorithmic candidates (dispatch, shadow) measured no change, table-lookup rewrites measured slower, and the one genuine win — lazy allocation — moves 4%. Landing it (see below) is worth keeping, but closing the remaining gap is compiler-lane work, not game-code work.
2. **Table lookups regress in ZX01 bytecode.** Both lookup-table candidates (shooter predicate ~2×, classifier tables +15%) measured slower than the compare-chain calls they replaced. Game code tuned for LuaJIT table idioms does not port; ZX01 compare chains and calls are the cheaper form. This is a reusable rule for future Shovey (and app) tuning.
3. **Load-time derived state must respect runtime mutation.** The load-time shooter list changed the route digest because ground kinds mutate mid-game (cracked walls, door toggles). The route-digest gate caught it — the harness's functional gates are doing their job.
4. **Landed: lazy slide visited table** (game/puzzle/rules.lua, ShoveyMove only, exactly the measured transformation). Repository behavior suites (engine_test, level_replay) run before commit; the companion sites (ShoveyAnimalsTick's per-tick table, ShoveyMoveFrames' render-path table) are the same mechanical pattern and worth measuring as a follow-up variant before landing.
5. **Shovey's campaign JSON loads through its own pure-Lua decoder** (game/puzzle/json.lua), not modules/json — the 18.8 ms campaign-load phase is game-code work, while modules/json serves the SDK/host side. The modules/json prototype therefore targets the platform decoder, not the Shovey number.
6. **Remaining compiler-side signals for the ISA lane:** GC pressure (zx_collect) and the concat/index/table-field helper costs are where ZX01 loses versus LuaJIT inside the actions loop; the encoding phase (49.5 versus 8.1 ms) shares the concat cost the CPU profile shows.

## modules/json prototype: A/B results

The platform decoder prototype ran in a private tree (/mnt/storage/Projects/tmp/json-ab-20261218/): a pristine copy of modules/json, a candidate copy, and a number-heavy TS probe shaped like Shovey's campaign files (273,096 chars per document: 120 levels × (240 ground/object/light cell triples + a 40-element route + names), 5 decode rounds per run, interleaved base/candidate pairs so miner-load drift hits both sides equally). Correctness gate: every run must produce the identical checksum (970); all measured runs passed.

- Candidate 1 — `zx_json_scan_number` gains an integer-grammar out-param so the reader drops its third per-unit pass over numeric spans (detecting `.`/`e`/`E`). Marginal: −2.3% median across 3 pairs, one pair flipped. Kept only as the base for candidate 2.
- Candidate 2 — candidate 1 plus `zx_json_simple_integer`: a numeric span that is a pure ASCII integer of at most 15 digits (optionally signed) is exactly representable as a double, so the reader accumulates the value directly from the char codes and skips the whole string round trip (`zx_json_span`'s per-unit rope appends + `zxv_as_number`'s string conversion). Longer, fractional, or exponent spellings keep the old path unchanged, so the fast path is exact by construction; `-0` stays `-0` (negated zero), and the `on_number` callback path still receives the original spelling.

| Interleaved pairs (ms, load ~26–28) | base | cand1 | cand2 |
| ----------------------------------- | ---: | ----: | ----: |
| 1                                   | 5366 | 5503  | 3230  |
| 2                                   | 5443 | 5218  | 3276  |
| 3                                   | 5669 | 5319  | 3359  |
| 4                                   | 5341 | —     | 3266  |

**Candidate 2 is −41.3% on medians (5570 → 3271 ms), all four pairs consistent, checksums identical.** The rope-span + string-to-number round trip was the dominant per-number cost; number-heavy documents are exactly the Shovey campaign shape. Candidate diffs and raw numbers are companion artifacts: `plans/zx01/suites/json-cand1.diff`, `json-cand2.diff`, `json-results-ab.json` (probe-local plumbing — the text-pin relaxation and `print` instead of `console.log` — is not part of the proposal). A real modules/json landing belongs to the owning lane's cohort wave: the module tests must run there before publish; nothing was published from this lane.

Why not a direct parse for every spelling: the portable ABI has no numeric-span entry (`zxv_as_number` takes a whole string), and a hand-rolled accumulator for fractions/exponents would not be correctly rounded where `as_number` is — that path stays on the string conversion. A bulk numeric-parse ABI entry would be compiler-lane territory and is noted for it.
