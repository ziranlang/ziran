# Multiple windows of one app on Linux

Each trial starts four independent native desktop processes on one private 1280 × 900 Xvfb display. The same `.zx` file is launched through the checkout’s built `ziran-compile run` driver each time. Each process has its own home and application data. The SDK cache is shared. The driver, renderer and application hashes must stay stable, and the running renderer is checked against the expected binary. Two preliminary Workbook runs through the checkout wrapper were discarded because automatic builds changed the binaries.

Breeze opens its initial screen without further input. Each Workbook opens a distinct two-sheet ODS document with 4,097 rows on the first sheet. The test edits A1, saves, and checks the edited value, recalculation, sheet markers, precision, error cell, row count and last result using an independent export. It repeats the readback after closing each editor. The generated chart is lost in fixture conversion as documented in [the editor report](editor.md). This comparison covers cells only.

At one, two and four live windows, wait two seconds after the latest interaction and sum Linux `smaps_rollup` proportional set size (PSS) across disjoint app process trees. Reject swapped samples. Exclude the display server. Private memory combines clean and dirty private pages. The image column counts the `memfd:ziran-image` mappings within PSS. Distinct device and inode pairs identify separate backing files. Other processes can change the proportional cost of shared libraries. Earlier windows age while later ones launch. These are short desktop samples on a shared machine, not peak memory or GPU measurements.

## Reproduction

Run from this directory with the dependencies in [baseline.md](baseline.md), both application images and current SDK tools already built. Use an empty output directory to keep new trials separate from the retained results.

```sh
for app in breeze workbook breeze workbook breeze workbook; do
    python3 -B instances.py "$app" results/new || exit 1
done
python3 -B instance_report.py results/new
```

Run `python3 -B instance_report.py` to check the saved [Breeze](results/breeze-instances.jsonl) and [Workbook](results/workbook-instances.jsonl) trials. The output directory argument was added after capture to keep future runs separate.

## Omega results

All six trials completed. Each cell is the median of three trials in MiB. Extra cost is the median of each trial's four-window PSS minus its one-window PSS, divided by three.

| App | One | Two | Four | Extra cost per window | Private at four | Image PSS at four |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Inner Breeze | 178.07 | 352.89 | 723.63 | 181.85 | 691.17 | 83.19 |
| Workbook | 130.68 | 247.25 | 484.37 | 118.39 | 447.14 | 2.72 |

Every four-window sample had four distinct image files. If the four images could use one resident copy, the image-only saving would be at most 62.39 MiB for Breeze and 2.04 MiB for Workbook at these checkpoints. Neither is an observed saving. A future comparison must check the new backing identities, net PSS and edits independently. The remainder of private memory needs separate attribution.

## Linux idle reclamation and shared images

Renderer `734f523a7` asks glibc to release unused heap pages once the X11 event pump has been quiet for one second. Key presses, button releases and window configuration changes arm it again. A pending drag deadline takes precedence. A continuously busy pump can defer reclamation. This does not cap live document, texture or animation memory.

The [startup-only experiment](results/startup-reclaim) missed later allocations. In its first four-window Workbook run, private memory ranged from 82,748 to 111,848 KiB per process. A separate ten-edit diagnostic reached 133,856 KiB private after initially measuring 99,600 KiB. A renderer rebuild invalidated the next Workbook trial, which was excluded. After rearming on input, a separate ten-edit diagnostic checked each save and went from 89,008 to 81,792 KiB private. A temporary timing wrapper around glibc measured 0.90, 2.54 and 5.73 ms for the three Workbook calls and 0.31 ms for one Breeze call. These are individual call durations, not input latency measurements. Breeze grew from 163,980 to 170,312 KiB private as it kept running.

For the [final trials](results/idle-reclaim), run the reproduction above with `ZIRAN_SHARE_IMAGE=1` and the sequence `workbook breeze workbook breeze`. Use `python3 -B instance_report.py results/idle-reclaim` to check the saved rows. Both runs per app used the same driver and renderer hashes. The four processes shared a single backing object within each run. All eight Workbook saves passed before and after closing. No timing wrapper was loaded in these runs.

| App | One MiB | Two MiB | Four MiB | Four private MiB | Four image MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Workbook | 100.05 | 197.75 | 383.53 | 323.71 | 0.68 |
| Breeze | 183.56 | 332.38 | 656.97 | 591.21 | 20.80 |

The earlier three-run baseline above and these two-run medians span different builds and system loads. Other processes used some common libraries during the measurements. The four-window changes of 100.84 MiB for Workbook and 66.66 MiB for Breeze are descriptive, not isolated effects. Breeze's single-window median increased by 5.49 MiB. The [matched launcher test](launcher.md) separates out the immutable image bytes. Reclaiming unused private pages works independently of the opt-in launcher. Neither mechanism shares mutable state across documents.
