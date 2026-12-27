# Workbook memory pilots on Linux

Use the checkout with installed app dependencies, Xvfb, python-xlib, xdotool and ssconvert. Resolve libspreadsheet-1.12, libgsf-1, libgoffice-0.10 and librsvg-2.0 through pkg-config. Set `ZX_BASELINE_OUT` to a fresh absolute result directory for a new campaign. The default is `results/baseline` here. Run in sequence from the SDK root, with each build in its own project.

```sh
bench=tests/benchmarks/applications/shared-module-memory
python3 -B "$bench/baseline.py" prepare
(cd ../../kryon/workbook && ../../ziran/ziran/ziran build .)
(cd ../../waozi/werkzeug && make linux)
python3 -B "$bench/baseline.py" verify
python3 -B "$bench/baseline.py" pilot-inputs
python3 -B "$bench/baseline.py" pilot
python3 -B "$bench/baseline_check.py"
```

`prepare` preserves the first pre-build probe. All offsets and excluded tails are bytes. Aligned counts are multiset intersections. Anywhere counts allow repeated guest blocks. `verify` requires a unique full guest match in the executable. Source fingerprints combine the Git binary diff against HEAD with untracked input names and file digests. The SDK scope includes src, tools, Makefile and launcher. Module repositories have their own records.

`pilot` also takes explicit orders such as `AB BA`. A runs `../../ziran/ziran run build/workbook.zx -- FIXTURE` and B runs `build/werk --app workbook`. AA uses the same image with distinct documents. CD opens the unrelated Calculator and Calendar tools in separate Werkzeug processes and tests keyboard navigation. Only spreadsheets have calculation and undo. Each run owns a fresh Xvfb server. HOME, settings, broker data, state and runtime directories are private. A needs the build's XDG package cache and SQLite headers. No owner document is opened. Each spreadsheet has a numeric input and dependent formula. A changed rendered frame and independently recalculated file must follow editing. A second change is undone, saved and checked again after WM close. Idle follows a one-second wait. Frame time is the first mapped nonblank frame detected by pixel sampling, with interaction verified later. Sampled startup PSS is a lower bound.

Sum only `rollup` rows across distinct process identities at a checkpoint. Memory units are KiB, CPU and start identity use system ticks, sample timestamps are monotonic nanoseconds. Other rows aggregate mappings by basename, device, inode, file offset and permissions. Rollups bracket smaps. Allow observed movement plus less than one KiB per mapping for truncated proportional counters. Retry up to three times. Rejected attempts remain in the logs. Exit is the launch arm's status. `runs.jsonl` also records empty process trees after last close. Xvfb and the test tools are measurement infrastructure.

The Linux launcher selects ziran-ui and supplies provider and image descriptors (`src/compiler/driver/run_image.c`). The driver copies the input to a fresh `memfd:ziran-image` on each launch. Even AA uses distinct image inodes. The runner retains the read-only mapping and decodes functions on demand (`zx-runner/src/platform/image_file.h`). Werkzeug's embedded-app module passes the resource bytes to `zx_protected_load` in its child runtime. This selects `LOAD_EAGER` in `zx-runtime/src/zx/protect.c`. `read01.h` allocates decoded bodies and copies nonresident resource payloads. Both runtimes in Werkzeug share one PID. The coordinator's temporary selector was unset for the baseline.

## Reading the recorded campaign

`before.json` reproduces the original disk probe. `sources.json` was collected before the app builds and `inputs.json` immediately afterwards. The compiler lead's production digest at build time agrees with the recorded post-build digest. The SDK, compiler and runner working trees changed during the build interval. `pilot-inputs.json` separately identifies the restored launcher toolchain and the UI runner actually used for measurements. The three app images and native host retained their post-build hashes. The initial build snapshot predates separate capture of Auth, Entity and Clock revisions, which are recorded at pilot time. Do not use the historical probe or the build-time headless runner as the identity of a measured process.

Preflight records include cache setup, cold provider compilation, a diagnostic direct compiler run and trials during other UI work. The accepted set uses the checkout launcher throughout. Pilot selection excludes detected concurrent Workbook or Werkzeug processes, swapping, unreconciled counters and changed binaries. It cannot ensure a completely idle machine. An unrelated UI can still change proportional charges to common libraries. Compare simultaneous idle PSS by order and keep startup observations separate.

Three accepted pilots per order produced these median idle totals in KiB. A is standalone Workbook and B is Workbook in Werkzeug.

| Order | Median PSS |
| --- | ---: |
| A | 110786 |
| B | 187474 |
| A then B | 281025 |
| B then A | 285022 |
| A twice | 199171 |
| Calculator then Calendar | 276806 |

Both orders shared the Gnumeric library inode. The two standalone instances each had a separate 696 KiB image mapping. These measurements establish the baseline only. They do not estimate candidate savings.
