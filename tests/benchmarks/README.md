# Reproducing the benchmark page

See also the [jq filter benchmark](jq/README.md) for standalone JSON workloads
and the [database benchmark](databases/README.md) for the C interfaces of
SQLite, PostgreSQL, MySQL, MariaDB and DuckDB.

The page reads [platform reports](../../website/site/assets/benchmark-platforms.json)
and [runtime and application pairs](../../website/site/assets/benchmark-pairs.json).
Use those indexes to select baselines. The older unqualified LÖVE JSON, Python,
Tk and standalone coverage probes are outside the selectable page groups.
Run `python3 -B website/scripts/site_benchmarks.py --check` to validate the paired
index without rewriting it.

## Local measurements on 26–27 December 2026

The [full sweep](suites/omega-20261226/README.md) covers all 12 runnable groups.
See the [input inventory](suites/omega-20261226/inventory.md) for hardware,
baselines and missing platform pairs. The later [LÖVE and Shovey runs](suites/omega-20261227/README.md)
measure the updated SDK, including every web and Win64 under Wine workload.
The [locked Shovey comparison](suites/omega-locked-20261227/README.md) uses the
app’s installed packages. See the [physics and lookup diagnostics](suites/omega-refresh-20261227/diagnostics.md)
for the costs measured inside the simulation and Lua table operations.

The page uses the 26 December sweep for ZX01, GUI, CUI, Material UI, React
Native, cleverWASM and WASM-4. The LÖVE downloads use the last complete
four-pair capture for each target in round nine (Linux 9c, web 9b, Wine 9
and Android 9). The [round summary](suites/omega-20261227/round-nine.md)
pools all three Linux captures. The rendered Shovey report uses locked
packages. [Report hashes](suites/run-status.json) identify each selection.
These are shared-host measurements with different SDK snapshots.

## Measurements

Use the canonical SDK checkout, a fresh absolute output directory `$out` and
one timed suite at a time. Set `b=tests/benchmarks`, `MAKEFLAGS=-j1`, `JOBS=1`,
`ZIRAN_BUILD_JOBS=1` and `EMCC_CORES=1`. Start GUI jobs with `DISPLAY`,
`WAYLAND_DISPLAY`, `XAUTHORITY` and `DBUS_SESSION_BUS_ADDRESS` unset and
`HARMONY_DESKTOP_RECOVERY=0`. Use a short private `TMPDIR` for Chromium sockets.
The runners below use private displays. The Material command starts its own
through `tools/private-display`.

| Page group | Complete capture command or procedure | Baseline scope |
| --- | --- | --- |
| [ZX01](zx01/comparison/README.md) | Build `make -j1 build/ziran-compile` and `make -j1 -B build/zx-core`, freeze both build IDs, then use the command below | 10 contracts, 32 pairs, startup and workload per runtime |
| [CUI](cui/README.md) | `npm run bench:cui -- --json "$out/cui.json"` | 8 Linux scenes, 57 frame digests each |
| [LÖVE](love/README.md) | `tests/benchmarks/love/run --platform linux --output "$out/love-linux.json"` | 24 workloads on Linux |
| LÖVE web | `tests/benchmarks/love/run --platform web --output "$out/love-web.json"` | 24 in Chromium, including batched WebGL arithmetic |
| LÖVE compatibility | `tests/benchmarks/love/run --platform windows --wine --output "$out/love-wine.json"` | 24 Win64 workloads under Wine on Linux |
| [Material UI](mui/README.md) | `tools/private-display npm run bench:mui -- --json "$out/mui.json"` | 30 startup and interaction measurements across 6 Chromium apps |
| [WASM-4](wasm4/README.md) | `tests/benchmarks/wasm4/run --work "$out/wasm4" --keep --output "$out/wasm4.json"` | 9 Chromium workloads, 128 repeated calls per bracket |
| [React Native](react-native/README.md) | `python3 -B "$b/react-native/run.py" --output "$out/react-native.json"` | 8 selection patterns on Android |
| LÖVE Android | `tests/benchmarks/love/run --platform android --serial "$ANDROID_SERIAL" --output "$out/love-android.json"` | 24 on Android |
| [cleverWASM](cleverwasm/README.md) | Use the full 162-input procedure below | Linux x86-64, 65 original ZX01 pairs and 11 additional fixed cases are separate subsets |
| [Linux / Web](gui/README.md) | `python3 -B "$b/page_inputs.py" gui --output "$out/gui-before.json"` then `make -j1 build/ziran-ui` then `python3 -B "$b/gui/run.py" --inputs "$out/gui-before.json" --work "$out/gui-artifacts" --sessions 8 --variants current,web --output "$out/gui.json"` | 6 apps with complete Linux and web pairs |
| [Shovey](applications/shovey/README.md) | `python3 -B "$b/applications/shovey/capture.py" "$out/shovey" --lock "$lock" --memory-mib 8192 --headroom-mib 2048 --scratch-mib 4096` | 7 alternating rendered pairs, campaign, separate phases |

For both Android runs, export `ANDROID_SERIAL` from the verified physical
inventory, hold the device lock and check disposable packages before and after.
The measured phone was a Moto e6 play running Android 9, ARMv7. Keep native
Windows distinct from the Wine measurements. The other unmeasured or unsupported
platforms are listed explicitly in the platform index.

Apply the twofold Shovey goal only to launch-to-exit medians from the same
verified rendered run.

## Input identity

For GUI, verify the sources through packaging with `--inputs`, then verify the
packaged files through the last session as described in the [runner notes](gui/README.md).
For suites consuming SDK sources throughout, use `page_inputs.py` before
building and immediately after the last measured process. The optional target is required only for LÖVE (`linux`, `web`, `wine`,
`android`). The manifests record source bytes including nested SDK repositories,
load, host and revisions. They complement the runner's artifact and output
checks. For example, run these three commands in order.

```sh
python3 -B "$b/page_inputs.py" love --target linux --output "$out/before.json"
tests/benchmarks/love/run --platform linux --output "$out/love-linux.json"
python3 -B "$b/page_inputs.py" love --target linux --before "$out/before.json" --output "$out/after.json"
```

Reject a changed capture. A clean before/after comparison does not prove an
idle machine or rule out a transient edit. Record uncommitted inputs and any
concurrent activity. Only use a selected, verified SDK for a release comparison.

For runtime comparisons save the actual managed build IDs as `$compiler` and
`$core` and record the timing conditions, reserved logical CPU and any profilers
in `conditions.json`. Use the exact command used to build the compiler.

```sh
python3 -B "$b/zx01/comparison/freeze_sdk.py" --compiler-build-id "$compiler" \
  --core-build-id "$core" --compiler-command 'make -j1 build/ziran-compile' --output "$out/sdk.json"
python3 -B "$b/zx01/comparison/run.py" --current-sdk "$out/sdk.json" \
  --conditions "$out/conditions.json" --cpu "$cpu" --pairs 32 --output "$out/zx01.json" \
  --markdown "$out/zx01.md"
```

For cleverWASM, `$inputs` is a fresh executable scratch directory. The first
step needs network access. The second builds the pinned JIT host and needs a
separate memory allowance. The final step enforces its own budget, verifies
all archived identities and checks the recorded CPU affinity.

```sh
sh "$b/cleverwasm/prepare.sh" "$inputs" --inputs-only
sh "$b/cleverwasm/reference.sh" "$inputs"
python3 -B "$b/cleverwasm/refresh.py" --inputs "$inputs" --work "$out/cleverwasm" \
  --cpu 31 --memory-mib 7168 --all --external-calls --adapter-transition
```

## Comparing results offline

Run `python3 -B tests/benchmarks/compare_workloads.py love-linux "$out/love-linux.json" --output "$out/love-linux-delta.json"`
for each comparable four-pair group, replacing `love-linux` with the relevant
file stem above. Each side has 20 timed samples per row. Positive time changes
are slower. The result includes both reference and ZX medians, raw report
hashes and environmental differences. Changes to work, protocol, input bytes
or validation frames can prevent a comparison. Reviewed import changes and
the unchanged native LÖVE timer are recorded by their exact hashes. The tool
cannot establish causation or statistical significance. Preserve failed rows
and compare only complete, validated samples. The specialized runtime, GUI,
cleverWASM and Shovey formats use their own validators.

Run `python3 -B tests/benchmarks/compare_pairs.py zx01 "$out/zx01.json" --output "$out/zx01-delta.json"`
for the startup, workload, CPU, RSS and file size measurements. The tool checks
raw process statistics and output contracts and reports new runtime cells
without a historical change. Use `gui` and the GUI report paths for Linux and
web. Only successful native and web pairs contribute rows. Check the separate
`missing` field for failed or incomplete app runs. Compare both legs with
their own earlier measurements. Native pixel changes and browser frame
callbacks have different meanings. No command in this section writes site data.
