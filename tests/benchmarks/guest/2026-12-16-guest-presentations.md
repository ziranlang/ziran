# Breeze Pacer on Linux, 16 December 2026

The [per-process measurements](2026-12-16-guest-presentations.csv) compare
Breeze `1b65015ff` with a version that batches guest diagnostics until the next
shell frame. Both portable host images used the same compiler and launch
configuration. The SDK was at `673d1d5f7` when
the images were built. The measured runner inputs matched the checkout by
SHA-256. The two instrumented embedded-app providers count guest execution
in the same native X11 host. Only the adaptive provider enables the shared
LLVM guest compiler. These historical images predate the current ZX01 build.

```text
Original Breeze  d8192ca4d10cd0d09a53062a0965f29a5e895e7a44496a50e5593fce44934319
Revised Breeze   972dd367aadce0d2a57de0529d25c667808d7632f587373ccddba1b5352233a2
Host compiler    55de5f233c5699e2528ee7b24b6aed1af689ea9a96d6cee0ba6b08cee128e36b
Linux runner     eb5acc39435b29be16ddff62ccce5ceff3edbb4c01c340c22e815fb3f7cc3051
```

Each process started with an isolated copy of the verified Pacer download
(`41f9567c39c2ff6c9c5cf92696a8081a08d864da12ebd9795b05eeac8d3ac56d`) on ext4, with no saved rounds. Only the signed catalog
and its signature were requested from the private development server.
The timer excludes downloading the guest, starting Breeze and navigating
to **Apps → Guests**. Cold means the first Open in this process. Warm means
Open after a successful round and Close in the same process. The OS file
cache was left intact.

On a private 1280 × 1024 Xvfb display, the driver sent XTest presses and
polled XGetImage for the guest hint, the changed round glyph or the removal
of the hint. Times start just before the button press and end at the first
matching pixel sample. They include event delivery, presentation to the X
server and sampling delay. They exclude physical display scanout. The
regular series allowed 65 ms after positioning the pointer before each
first action. Each later action followed the observed response, saved-state
check and a 12 ms pause. The driver checked both SQLite counters after each
action and the original count on reopen.

The six blocks each used four orders of the four combinations, balancing
position and the preceding combination. The CSV labels `original` and
`revised` identify the Breeze host. `mode` applies only to the guest.
`trial` groups four corresponding processes and `position` records their
order. `warm_02_us` through `warm_41_us` are the 40 subsequent button
presses after the first warm action. Each cell below gives the median and
the nearest-rank p95 in milliseconds. Each combination has 24 samples per
open, first action or close and 960 subsequent actions. All samples are
included.

| Breeze | Guest | Cold open | Cold first action | Warm open | Warm first action | Subsequent actions | Cold close | Warm close |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Original | Portable | 17.61 / 27.73 | 13.47 / 18.58 | 9.81 / 20.30 | 12.35 / 20.27 | 3.91 / 10.62 | 1.83 / 2.32 | 5.59 / 12.27 |
| Revised | Portable | 13.75 / 17.52 | 7.65 / 15.01 | 5.83 / 9.27 | 7.06 / 10.40 | 3.95 / 10.28 | 2.05 / 3.17 | 5.28 / 12.61 |
| Original | Adaptive | 16.57 / 25.33 | 13.01 / 20.47 | 8.19 / 21.35 | 11.99 / 17.21 | 3.90 / 10.11 | 1.85 / 2.09 | 5.30 / 10.29 |
| Revised | Adaptive | 14.13 / 25.24 | 7.68 / 8.85 | 5.99 / 9.00 | 6.95 / 8.39 | 3.93 / 6.30 | 1.96 / 2.70 | 5.30 / 7.44 |

On each cold and warm open, guest-related data writes before the first
frame submission fell from two to one. On every first action they fell
from three to one, the round save. Each of those four operations read the
install record once instead of three times. In adaptive mode, median time
in writes on the cold first action fell from 8.28 to 3.08 ms. The guest
callbacks themselves took about 0.02 ms excluding the broker. All 24 paired
cold first actions and all 24 warm first actions improved in adaptive mode.
In portable mode the corresponding counts were 23 and 24.

The cold open in trial 6 took 194.13 ms with the revised adaptive host.
The synchronous opening diagnostic accounted for 184.02 ms. Cold close
medians rose by 0.22 ms in portable mode and 0.12 ms in adaptive mode.
Subsequent action medians rose by 0.04 and 0.03 ms respectively. Their
revised p99 / maximum times were 12.80 / 13.84 ms in portable mode and
11.44 / 14.13 ms in adaptive mode. There is no consistent Pacer speedup from
switching providers. The gain on first interaction came from the host.

All 96 processes displayed the same sequence of 42 distinct round glyphs.
The driver checked both stored counters after all 4,032 actions.
The two sessions issued 3 and 83 broker calls with no declines. Each cold
session had 15 portable guest entries at acknowledgement and 18 at close.
Each warm session had 12 and 255. Acknowledgement counts are included in
close totals. Each combination executed 6,552 portable entries, with zero
compiled entries, attempts, publications or worker time. No sample had
`libzxguest.so` mapped. Pacer's short callbacks never met the work threshold
for starting the compiler.

## Host memory

These are whole-process medians rounded to the nearest KiB. Ready
is the Guests page before Open. Peak RSS uses Linux `VmHWM`, including
startup. Peak PSS is the largest sampled `smaps_rollup` value. Samples
cover ready, opens, first actions, every tenth warm action, the last action
and both closes. Closed is 40 ms after the last close became visible.

| Breeze | Guest | RSS ready | Peak RSS | RSS closed | PSS ready | Peak PSS | PSS closed | PSS change from warm action 1 to 41 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Original | Portable | 160,552 | 162,652 | 162,652 | 117,366 | 118,416 | 118,416 | 21 |
| Revised | Portable | 156,698 | 158,868 | 158,812 | 113,531 | 114,570 | 114,566 | 27 |
| Original | Adaptive | 157,728 | 159,870 | 159,870 | 114,566 | 115,664 | 115,656 | 26 |
| Revised | Adaptive | 158,430 | 160,706 | 160,574 | 115,396 | 116,518 | 116,514 | 20 |

On the revised host the median within-process PSS increase from ready to
peak was 1,061 KiB portable and 1,076 KiB adaptive. At close it was still
1,057 and 1,075 KiB above ready. The median paired difference in peak RSS
between adaptive and portable was +246 KiB. The run covers one reopen per
process and cannot establish long-term memory stability.

The first process on each display used the original portable host. Those
six processes already mapped `libLLVM.so.19.1` alongside Mesa GLX and
Gallium at ready. Excluding the entire first four-process trial of each
block leaves 18 paired trials with no LLVM mapped at ready. Cold first
action medians still fell from 13.26 to 7.62 ms portable and from 12.69 to
7.45 ms adaptive. The Linux measurements do not establish Android frame
times for this revision, physical ARM64 performance or Wasm parity. Adaptive
execution remains opt-in.

The CSV uses microseconds for elapsed time and KiB for memory. `delivery`
ends when Breeze dequeues the press. `toSubmit` runs from there to the first
XCopyArea covering the counter. The data store and protected call probes
cover that interval. `child` includes `broker`, which can include `write`.
These spans overlap. `uncertainty` is the gap between the final two pixel
samples. `sustained_write_us` and `sustained_child_self_us` are per-process
medians for the last 40 actions. The latter subtracts time in the broker.

## Immediate input and failed writes

In two additional runs, the driver pressed Pacer immediately after the
first visible guest frame, without waiting for the mount diagnostic.
The press followed the detected frame by 0.18 ms in portable mode and
0.24 ms in adaptive mode. The first saved count appeared 8.76 and 11.90 ms
later, respectively. Both inputs preceded the recorded mount. These are
individual observations, excluded from the regular series.

Each fault used a SQLite `BEFORE INSERT` trigger after reopening at round 1.
The same checks passed with both providers.

- Rejecting `guest-metrics` logged the failed diagnostic while the displayed
  and saved counts both reached 2. The previous on-disk diagnostic still
  had no confirmed input. Removing the trigger and closing recorded the
  input, action and all three broker calls.
- Rejecting `guest-data-breeze-pacer` left both stored counters at 1 through
  close. The host recorded the confirmed input and kept `actionMs` at −1.
  The Pacer build measured here incremented its count before saving and
  ignored the reply. It showed 2 during the failed session. Breeze later
  [fixed the display after failed saves](https://git.waozi.xyz/waozi/breeze/commit/ab8fb104d6d7afcc56216c0da13912b17253e738).
