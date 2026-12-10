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

## 2026-12-10 · X11 scroll baseline

Alpha under `/run/lock/ziran-benchmark.lock`, private Xvfb, root `170f160` with
then-pending text wrap patch `bef739d`. One second of wheel input at 60 Hz.
Host work ends at X11 present submission. Terminal includes its async frame
callback. Missing updates count 60 Hz slots without XDamage in the private display.

| App | Wheel host ms p50 / p95 / p99 | XDamage gap ms p50 / p95 / p99 | Missing updates / 60 | PageDown host ms p50 / p95 / p99 |
| --- | ---: | ---: | ---: | ---: |
| Modules Love README | 6.911 / 9.012 / 29.573 | 16.678 / 17.558 / 42.818 | 3 | — |
| Kanban, 500 cards | 8.881 / 10.399 / 13.270 | 16.761 / 17.775 / 19.358 | 0 | — |
| Large Workbook | 13.855 / 15.051 / 18.690 | 16.647 / 17.190 / 17.824 | 1 | — |
| Habits, 100 habits and 6,000 days | 23.893 / 27.305 / 34.772 | 24.205 / 27.061 / 28.102 | 19 | 50.773 / 81.489 / 81.489 |
| Terminal, 6,000 lines | 8.178 / 27.465 / 32.441 | 17.544 / 38.403 / 40.800 | 11 | — |

Each app received eight PageDown inputs. Missing timings indicate zero visual
updates. Stock X11 has no kinetic fling.

The rounded coverage cache moved Habits wheel host work to 5.869 / 9.599 /
15.431 ms, with one slot without XDamage. PageDown took 15.928 / 21.186 /
21.186 ms. The desktop cache hit 10,743 of 10,747 mask lookups.

## Landed or landing

- Root JSON in C (1f815a5) and the native runtime cache (143a50a).
- Module ports with the speed-ups: json, text, time, i18n, rpc, sync, csv,
  formula, kanban.
- Runtime and garbage collector (44d764d), browser bridge (54e6685), X11 text
  cache (ab52543), storage, http and app in C.
- Queued for the root: the CSS cache fix and one tree update per tap, UI tree
  reset, browser lazy local frames.

## Open

**Smooth scrolling everywhere** (owner 2026-12-10: "it should be realyl smooth").
The wrap cache (`bef739d`) brought the Modules app to 60 updates per second:
Love README 681 → 6.9 ms, sidebar 376 → 10.8 ms. Still missing system-wide:
X11 reads only core wheel buttons (48 px jumps, no touchpad precision), every
scroll surface jumps instantly, and Android drags have no fling. Next, in the
10× lane: one C scroll engine in the core (eased wheel, precise deltas, kinetic
fling, keyboard, focus and scrollbar, nested chaining, reduced motion), XInput
2.1 smooth scrolling, Android fling on Choreographer frames, browser deltaMode,
no style or layout on a pure offset change, and retained content that paints
only the exposed strip. Gate: zero missed frames and under 4 ms of frame work on
Alpha, with frames at rest pixel-identical.

**Android tap to done in Habits** (owner: "must be 50x faster"). Moto, release
to the first changed frame, root `f086760`, Habits `eb3809e` → `edbc237`:

| Fixture | Before | After |
| --- | ---: | ---: |
| 20 habits, no history | 272 ms | 225 ms |
| 100 habits, 6,000 days | 8,033 ms | 923 ms |

The original 20-habit stack took 1,620 ms. The target is about 30 ms.

Linux, original app → signed stock build (root `5405828`, Habits `6588432`), Alpha
medians of six pairs in ms:

| Habits, profile | First paint | Counter editor paint | Record visible | Idle RSS (MiB) |
| --- | ---: | ---: | ---: | ---: |
| 1, fresh | 1,821 → 187 | 60.8 → 29.4 | 12.7 → 11.8 | 368 → 118 |
| 1, reused | 792 → 184 | 61.7 → 27.7 | 14.9 → 11.3 | 273 → 118 |
| 100, fresh | 1,797 → 233 | 74.2 → 69.8 | 35.5 → 25.2 | 375 → 122 |
| 100, reused | 822 → 220 | **63.2 → 72.1** | 35.8 → 23.3 | 280 → 122 |

The 100-habit editor regression is fixed by `8b7f448`: an invisible dialog
backdrop no longer repaints the whole window. With it, 100 habits reused is
66.9 → 47.3 ms (1.34× faster than the original) and fresh 64.5 → 45.7 ms
(1.62× faster than the original). Next:

- a keyed row cache that reuses unchanged rows' nodes, styles and layout (10× lane);
- with long history: Habits' tap handler (18.9 ms), the tree (19.6 ms) and the
  1 MB save (31.9 ms) on Alpha.

Option, not started: an append-only day journal would replace the 1 MB rewrite
with one bounded frame and a single file fsync per tap, keeping the JSON snapshot
readable for legacy. Legacy and journal writers can't share one live file
without a snapshot handoff. Legacy Habits is durable-first (`546abd2`), so
showing done before the save waits for the owner's decision.

Landed since: one serialization per save in Habits (`df4d590`, 150 → 133 ms with
history), framed storage (`ziran/storage` `630e211`, 155 → 135 ms with history),
and pointer-state invalidation (`44324b8`, hover 3.5–4×, release 3–3.5×). The
direct JSON writer missed its gate (the standard stringify row slowed from 0.131
to 0.205 ms) and was reverted. The slow hover cluster was CPU clock ramp on
Alpha, not Ziran work.

Also landed: paint-suffix damage (`1ed2733`), native row slot reuse (`925e4db`),
the `ui` row memo (`c249542`), editor damage (`196e5c7`), the JSON number writer
(`2d692f7`) and C local time (`a949349`, `ziran/time` `2be5610`; 5.7× native).
Published Habits, Alpha press to first changed paint, previous `e83ab8b` →
current `6e12ff1` with the row-memo opt-in: 20 habits 29.4 → 23.3 ms (1.26×),
100 habits with 6,000 days 74.9 → 65.9 ms (1.14×). SDK 5 → 6 → 7 alone made no
measurable difference.

1. Warm startup, parked at diminishing returns: Kanban about 135 ms on a warm
   display; Workbook about 273 ms, of which about 133 ms is Gnumeric's reader,
   which can't safely run in parallel.
2. Linux native scalar and object calls.
3. Win back the small losses from the runtime change: C JSON stringify, UTF-8
   encode, formula relocate and CSV format.
4. The Chromium formula column in the full app sequence.
