# GDB call-path diagnostic

These are unscored samples of compiler CPU activity. Debugger stops perturb execution. Use the separate fresh-process measurements for timing.

## Fixture

Run `python3 gdb-callgraph.py OUTPUT.json` in this directory. It requires the frozen `build/ziran-compile` SHA-256 `255edc5d96d521f9cc162d23ba2d8a54cd8f526786655e3ed7fe7cea2e0972fb` from compiler `377b402b9e12bb31fa495854b25f726f88640ee1`. It builds only a private C fixture with PIE, unwind tables, optimization, omitted frame pointers and no debug info. The direct and sampled fixture output hashes matched. All 16 samples recovered `fixture_leaf → fixture_middle → main`, yielding 32 caller edges. The driver independently checks object offsets against `nm` symbol ranges. `gdb-callgraph-fixture.json` records the identities, counts and peak child RSS (67,032 KiB for this run).

## Sampling and bounds

GDB 16.3 starts the executable directly, stops at main, and keeps ASLR enabled. Each continue uses one joined timer thread. It polls the Linux process CPU clock every millisecond for a 10 ms increment and sends SIGINT by pidfd. GDB stops without passing that signal to the inferior. This excludes time in debugger processing and descheduling from the target clock. Polling and signal latency make intervals approximate. Sampling ends after 512 stops or process exit. Unwinding stops after 64 frames. The inferior watchdog is 45 seconds after main and GDB has a 60 second outer timeout. The serial launcher acts as a child subreaper. GDB stderr is reduced to bounded diagnostic categories.

Only folded leaf-first paths with counts, object names, symbol hints and object-relative PCs are saved. No argument values, locals, raw stack bytes, absolute PCs, process maps or chronological traces are recorded. Each sampled object must be little-endian x86-64 ELF `ET_DYN` with first `PT_LOAD` file offset and virtual address zero. The base comes from its unique offset-zero mapping. Unmapped frames have no offset. Caller PCs can be return addresses. The compiler has `.eh_frame` and `.symtab` but no `.debug_info`, so inline calls are missing. Stripped library names are hints until resolved with matching debug data. Each sample contributes one leaf and one unwind status. A path of depth N contributes N − 1 caller edges.

## Application protocol

Run `python3 gdb-callgraph-app.py CASE OUTPUT.json` for Breeze or Practice (lowercase), serially in a coordinated window. Allow 1 GiB for the process group. Each arm installs locked sources into a private XDG cache, exposes the existing reference source includes, disables the C99 compiled cache and builds a private ZX image with the frozen executable. Both images must pass inspection and match byte for byte. The driver checks the compiler and app source manifest before and after each arm. The manifest does not cover every transitive module file. Child peak RSS is the Linux `RUSAGE_CHILDREN` maximum in KiB, not simultaneous group memory. The fixture and app harness reject an existing output path.

## Library resolution

Run `python3 gdb-callgraph-resolve.py OUTPUT.json CAPTURE.json [CAPTURE.json ...]` on valid, distinct app captures while the frozen compiler is present. The resolver checks the observed libc hash against `library-debug-attribution.json` and the local library, checks both ELF build IDs and the downloaded debug file hash, then resolves every distinct libc frame offset with `addr2line`. The debug data stays in a temporary directory. A separate preflight reproduced all 84 prior libc offset names with the pinned debug object.

`leaves` counts one executing frame per stop. `inclusive` counts each object and function at most once per path occurrence, even with recursion. `caller_to_callee` counts each adjacent edge occurrence. `nearest_compiler_to_libc_leaf` skips any intervening library frames to identify the nearest visible compiler ancestor when the leaf is in libc. It does not prove a direct source-level call. Library names in the original capture remain GDB hints. Use the resolved table for libc, and keep unresolved names as `??`.

## Frozen production results

Both direct and sampled images passed inspection and matched byte for byte within each app. No compiler rebuild occurred. `gdb-callgraph-practice.json` and `gdb-callgraph-breeze.json` contain source hashes, binary identities and the folded counts. `gdb-callgraph-resolved.json` contains the exact libc names and weighted summaries. All 209 samples unwound to completion, with zero truncated paths. Recounting paths, edges, leaves and distinct libc offsets independently reproduced the totals.

| App | Samples | Edges | Compiler leaves | libc leaves | Image bytes | Max child RSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Breeze | 145 | 1,533 | 116 | 29 | 21,853,296 | 585,492 |
| Practice | 64 | 746 | 42 | 22 | 13,429,160 | 315,616 |

All 60 distinct libc frame offsets resolved using debug data for build ID `e907bd205d03af51e2d0b55c81ba97353bd2e3f5`. The exact symbol name differed from the GDB hint on 28 of 29 Breeze libc leaves and all 22 Practice libc leaves. A different spelling can include an alias.

| Inclusive compiler symbol | Breeze | Practice |
| --- | ---: | ---: |
| `compile_source` | 108 | 46 |
| `zx_encode_graph` | 36 | 17 |
| `load_module` | 33 | 17 |
| `frontend_operand_rules` | 18 | 6 |
| `lower_function` | 17 | 8 |

Inclusive counts overlap. A single path can appear in several rows. On Breeze the most frequent compiler leaf was `held_node` (8), followed by `emit_body` and `mark_writes` (5 each). On Practice `held_node` had 3 leaf samples.

The resolved strcmp, memcpy and memset implementations accounted for 18 of 29 Breeze libc leaves (9, 6, 3) and 12 of 22 Practice libc leaves (6, 3, 3). The nearest visible ancestors were distributed across the compiler. Breeze had two strcmp observations under `parse_assignment_operator` and two memcpy observations each under `append_instruction` and `append_tokens`. Practice had three memset observations under `source_alloc`, two memcpy observations under `emit_run` and two strcmp observations under `frontend_javascript_source`. The small counts and missing inline frames preclude attributing the library cost to one source-level caller or predicting an end-to-end speedup.

## Independent review and next measurement

A separate read-only review reproduced every weighted table row: 209 samples and 2,279 edges, with complete paths reaching `main`. Recorded tool and capture identities matched, as did both per-app image hashes and sizes. All 21 libc offsets shared with the earlier exact-debug reference have identical labels. The reviewer did not independently fetch debug data for the 39 new offsets. Run `python3 -B gdb-callgraph-review.py` for the retained aggregate/hash audit; it does not rebuild or execute the compiler and does not redownload debug data. Exact attribution means matching debug identity and labels at recorded PCs. A caller PC may be a return address, and `addr2line` can report an inline helper; labels alone cannot establish physical callees.

All 11 `held_node` leaf samples (8 Breeze, 3 Practice) share the caller offset `0x1311d2`. Disassembly places the call at `0x1311cd` in the later-round entry loop of `semantics/checking/held_types.h`. An earlier, different-input diagnostic visited 2,068,832/814,960 recorded actions over eight rounds; those are historical work counts, not counts from this campaign. The next bounded diagnostic will count visits, eligibility, actual mutations and CPU by round/node kind using the unchanged full solver. Any activation proposal must preserve occurrence order, shared nodes, enclosing functions, the precision transition after round six, the twelve-round limit, nullable-only effects and callback/member mutations. No operation-skipping implementation is selected or measured yet.

Local aggregate audit: registered `desktop_run` receipt `ed50974990db157ca1a1728c2a4bfbd2f3ef`, exit 0. All 209 samples, 2,279 edges, 60 libc offsets and 21 prior labels passed. This checks retained evidence; it is not a fresh application benchmark or a second independent debug download.
