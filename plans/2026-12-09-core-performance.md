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

## Landed or landing

- Root JSON in C (1f815a5) and the native runtime cache (143a50a).
- Module ports with the speed-ups: json, text, time, i18n, rpc, sync, csv,
  formula, kanban.
- Lane 1 is landing the runtime and garbage-collector change.
- Lane 2 is landing the browser bridge.
- The X11 text cache comes with the UI batch.

## Open

1. Warm startup of Kanban (about 200 ms) and Workbook (about 280 ms): profile
   ZX load, module init, the first tree build, layout, paint and fonts, then
   cut the largest part.
2. Linux native scalar and object calls.
3. Win back the small losses from the runtime change: C JSON stringify, UTF-8
   encode, formula relocate and CSV format.
4. The Chromium formula column in the full app sequence.
