# Core performance: 10× at the core modules

The owner's goal, 2026-12-09: improve performance at the core modules by 10×,
and keep improving everything. All benchmarks run on Alpha under
`/run/lock/ziran-benchmark.lock`, as medians of five Linux or three Chromium
runs. The baseline is root `62c1729`.

## Where it stands

Milliseconds per operation, original → latest.

| Path | Linux | Chromium |
| --- | ---: | ---: |
| Native scalar call | .000246 → .000082 (3.0×) | .001753 → .001476 (1.2×) |
| String into C | .000276 → .000120 (2.3×) | .12462 → .008783 (14×) |
| Array into C | .000315 → .000120 (2.6×) | .024025 → .017175 (1.4×) |
| Object into C | .000677 → .000567 (1.2×) | .35330 → .05215 (6.8×) |
| JSON parse | 1.219 → .288 (4.2×) | — |
| JSON stringify | .2021 → .1355 (1.5×) | — |
| UTF-8 encode / decode | 47× / 193× | 75× / 202× |
| Markdown | 42× | 84× |
| RFC 3339 | 136× | 31× |
| i18n | 501× | 18× |
| Formula relocate | 1.9× | 3.5× |
| Formula column name | 2.3× | 2.7× direct, 3.5× slower in the full app sequence |
| CSV parse / format | 2.0× / 1.2× | 6.5× / 15× |
| Kanban load 500 cards | 5.64 → 3.73 (1.5×) | — |
| Kanban warm start / layout / paint | 240 → 202 / 38.6 → 24.4 / 13.2 → 9.7 | — |
| Workbook warm start / layout / paint | 300 → 279 / 12.7 → 11.7 / 16.5 → 11.5 | — |

## 2026-12-09 · Board and app baselines

Alpha medians in milliseconds. The startup rows use the original desktop test
with a fresh private X11 display. Later warm-display
startup timings use their own paired control.

| Path | Original | Candidate |
| --- | ---: | ---: |
| Kanban read and parse 500 cards | 6.310 | 5.174 |
| Kanban write 500 cards | 36.112 | 32.692 |
| Kanban poll with no changes | 0.000920 | 0.000891 |
| Kanban write one card and deliver watch | 0.06984 | 0.06367 |
| Kanban cold / warm start | 278.1 / 239.5 | — |
| Workbook cold / warm start | 319.8 / 299.9 | — |
| Chromium app JSON parse / stringify | 0.253 / 0.363 | — |

On the same warm display, the tree reset moved Kanban cold / warm from
224.2 / 137.9 to 221.6 / 135.1 ms, and Workbook from 300.6 / 276.3 to
299.7 / 273.5 ms. The large workbook document load still accounted for
about 133 ms in a warm Workbook start.

## Landed or landing

- Root JSON in C (1f815a5) and the native runtime cache (143a50a).
- Module ports with the speed-ups: json, text, time, i18n, rpc, sync, csv,
  formula, kanban.
- Runtime and garbage collector (44d764d), browser bridge (54e6685), X11 text
  cache (ab52543), storage, http and app in C.
- Queued for the root: the CSS cache fix and one tree update per tap, UI tree
  reset, browser lazy local frames.

## Open

**Android tap to done in Habits** (owner: "must be 50x faster"). Moto, release
to the first changed frame, root `f086760`, Habits `eb3809e` → `edbc237`:

| Fixture | Before | After |
| --- | ---: | ---: |
| 20 habits, no history | 272 ms | 225 ms |
| 100 habits, 6,000 days | 8,033 ms | 923 ms |

The original 20-habit stack took 1,620 ms. The target is about 30 ms. Next:

- byte-identical JSON stringify and UTF-8 encoding in the runtime (lane 1): with
  history, most remaining time is writing the 1 MB document;
- one document serialization per tap in Habits (Habits lane);
- narrower selector matching for the slow hover mode, where the tree costs
  about 10 ms more (10× lane).

1. Warm startup, parked at diminishing returns: Kanban about 135 ms on a warm
   display; Workbook about 273 ms, of which about 133 ms is Gnumeric's reader,
   which can't safely run in parallel.
2. Linux native scalar and object calls.
3. Win back the small losses from the runtime change: C JSON stringify, UTF-8
   encode, formula relocate and CSV format.
4. The Chromium formula column in the full app sequence.
