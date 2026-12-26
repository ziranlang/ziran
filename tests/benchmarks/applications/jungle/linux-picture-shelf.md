# Jungle Picture books on Linux · 2026-12-25

Six alternating pairs on Omega compared Jungle `51ace57` with `3112f9a` in private Xvfb. Each pair ran both builds, starting with the old build in odd pairs and the new build in even pairs. Each launch used a fresh profile. The machine was shared. Small differences can reflect scheduling noise.

Both packages used `ziran package app.tsx` with compiler `4c14083e8`. The SDK checkout moved between builds. To keep rendering comparable, both used the new package’s `ziran-ui` and provider libraries with their own `app.zx` and `program.so`. Replay used `run.py` with `WALK[:19]`, including both progress checks. The separate `portrait.py --package` check passed on the new package. It checks consecutive chapters and controls after resize instead of matching older incomplete portrait frames.

Times are milliseconds. Each samples column follows pair order. The sequence sums steps 3–10 within each run before taking the median. Peak RSS covers all 19 steps.

| Step | Old samples | New samples | Old median | New median |
| --- | --- | --- | ---: | ---: |
| welcome | 561.04, 324.71, 324.62, 370.21, 366.48, 323.68 | 480.81, 320.93, 313.05, 269.66, 271.57, 314.13 | 345.60 | 313.59 |
| library | 113.54, 80.08, 88.58, 89.66, 98.55, 85.43 | 92.44, 81.81, 85.18, 74.87, 91.63, 88.82 | 89.12 | 87.00 |
| pictures | 100.51, 67.52, 59.75, 66.31, 84.41, 50.92 | 67.1, 61.36, 69.25, 60.87, 66.08, 59.18 | 66.91 | 63.72 |
| landscapes | 59.31, 41.99, 51.04, 47.01, 61.58, 43.67 | 51.01, 45.8, 28.95, 24.65, 28.02, 25.82 | 49.02 | 28.48 |
| animals | 28.58, 25.29, 31.64, 28.28, 36.34, 26.63 | 31.73, 25.84, 34.96, 28.35, 27.58, 25.28 | 28.43 | 27.96 |
| book | 74.73, 63.52, 73.32, 65.66, 74.03, 60.76 | 70.85, 65.13, 84.87, 61.72, 68.12, 71.36 | 69.49 | 69.48 |
| page2 | 62.33, 60.52, 53.72, 64.83, 46.21, 68.38 | 47.38, 61.23, 58.39, 62.45, 54.16, 49.15 | 61.42 | 56.27 |
| page1 | 32.5, 31.46, 29.06, 25.9, 27.37, 13.83 | 30.89, 30.24, 30.44, 26.85, 35.92, 25.95 | 28.21 | 30.34 |
| shelf | 29.04, 27.68, 34.83, 24.11, 28.6, 28.72 | 33.27, 29.64, 30.21, 35.75, 21.5, 25.46 | 28.66 | 29.93 |
| chooser | 26.73, 34.91, 25.68, 24.92, 27.0, 24.1 | 29.98, 27.73, 32.57, 25.98, 24.0, 31.78 | 26.20 | 28.86 |
| Picture books sequence | 413.73, 352.89, 359.04, 347.02, 385.54, 317.01 | 362.21, 346.97, 369.64, 326.62, 325.38, 313.98 | 355.97 | 336.80 |
| Peak RSS (KiB) | 321840, 322652, 323064, 322264, 322100, 322712 | 315992, 313992, 314428, 314064, 313796, 314452 | 322458.00 | 314246.00 |

## Package SHA-256

- `51ace57` `app.zx` `f5b00c2fa8e3b42c4f8979ef3799967e66ed1a2a79dfa314a5168abf2dd66db8`
- `51ace57` `program.so` `23a47cd788104a0d31734f8b1947bca74c879ae8e40c23e758ca5805836337de`
- `3112f9a` `app.zx` `d1a249b2dbbaa9dc790314dcfb8694760db6be8825d6a5ba19331d9c24873111`
- `3112f9a` `program.so` `91641580bb673a41094c1ab54bda8b80110ebbafed032f26a57c016ef475475d`
- `3112f9a` `ziran-ui` `6de547548372250c863b370986ead297c6103c05b670d238d4baef60df58a764`
