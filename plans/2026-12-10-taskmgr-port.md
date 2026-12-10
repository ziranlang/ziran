# Task Manager on the new Ziran

Owner request 2026-12-10: port Task Manager to the new Ziran, as Werkzeug was.

Source of truth for behaviour: legacy `legacy/kryonlabs/taskmgr` (Ziran 0.x +
Kryon, about 8,000 lines). Target: `apps/waozi/taskmgr` (repository
`waozi/taskmgr`), today a Werkzeug guest only (`src/app.tsx`, `src/model.ts`,
`linux.c` provider, NVML helper already ported in c971260).

## Already ported

Windows/Processes/Performance tabs, window switch and close, Run New Task,
process tree expansion, sorting, SIGTERM with confirmation, refresh speed and
pause, kernel time, About, sysfs DRM GPU graphs, NVIDIA NVML helper with
per-process GPU shares, Ctrl+Tab, Ctrl+R and F5.

## Missing (each lands as its own verified commit)

1. Standalone `taskmgr` app: a native entry with its own window (400 × 480,
   resizable) using the same provider, `--gpu-helper` in that binary, launcher
   and `.desktop` entry, so Task Manager runs without Werkzeug.
2. Ctrl+1, Ctrl+2 and Ctrl+3 for the three tabs, and
   `TASKMGR_TAB=applications|processes|performance` for the initial tab.
3. Applications CPU and Memory columns, each totalling the window's process
   tree (its `_NET_WM_PID` plus descendants that no nearer window owns);
   windows without a PID show `-`.
4. Processes grouped by image name by default, with codex-family processes
   combined under `codex`; Options → Group Processes toggles it; `End Group`
   signals every member and reports partial failure.
5. Per-process GPU shares from DRM fdinfo counters for AMD, Intel and other
   drivers that publish them, next to the NVML path; shares below 10% show
   one decimal.
6. Performance: one stable `cardN` label, colour and GPU/VRAM reading per
   DRM card (unsupported counters show `n/a`), commit and kernel-memory
   totals, and adaptive B/KB/MB/GB/TB units.
7. Menu parity check against legacy File, Options, View and Help, including
   end-process confirmation as an option.

## Design notes

- A native app that provides its own host service declares it under
  `[services]` in `ziran.toml`, and the provider must sit in a subfolder:
  move `linux.c` and `service.json` to `provider/`, declare
  `taskmgr = "provider"`, and point `zx-package.json` `hosts.service` at
  `provider/service.json` so Werkzeug keeps consuming the same provider.
- The standalone entry `src/standalone.tsx` wraps the guest's
  `hostedView()` in a 400 × 480 window; the NVML helper already re-executes
  `/proc/self/exe`, so it works in either binary.
- Work happens in place in `apps/waozi/taskmgr` after the coordinator's Waozi
  cutover; until then only read-only inventory of legacy behaviour.

## Verification

Each step: `ziran check`, a native build, and a private-Xvfb GUI run through
the isolation harness, light and dark, compared with the legacy binary where it
still runs. GPU paths on Alpha's NVIDIA card and this machine's AMD card.

## Coordination

Task Manager is a leaf of the pending Waozi cohort. Each pushed head goes to
the coordinator for publication; Werkzeug then relocks to it.
