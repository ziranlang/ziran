# Android audio idle work: host evidence

Run `python3 tests/android/audio-idle.py` for regressions and
`python3 tests/android/audio-idle.py --benchmark` for the bounded comparison.
Raw results, compiler, host, source hashes and inputs are in
[audio-idle.json](audio-idle.json). The baseline is audio commit
`8bb1b0aeb252e830ce15485d002720363ee95530`, independent of future HEAD changes.
No sound device, Android process or phone was used.

The production mixer runs in one joined pthread. Both versions use `-O2`,
480-frame stereo blocks, a host sink paced every 10 ms, and three 500 ms
measurement windows per condition. Its thread CPU clock is sampled with
`pthread_getcpuclockid`, the per-thread CPU clock corresponding to
`CLOCK_THREAD_CPUTIME_ID`; controller CPU, compilation and shutdown are excluded.
Wall windows actually measured 500.06–501.03 ms. Counts are sampled before
shutdown. Sink pacing counts are write calls/sleep opportunities, not kernel
scheduler wakeup measurements.

| Production mixer condition | Median CPU ms, baseline → fixed | Blocks per window, baseline → fixed |
| --- | --- | --- |
| Paused retained voice | 0.571010 → 0.048020 | 51 silent → 0 |
| Drained empty queue (zero parts) | 0.630950 → 0.016810 | 51 silent → 0 |
| Active looping PCM control | 0.968798 → 1.060769 | 50–51 audible → 50–51 audible |

Fixed idle workers each entered one condition wait with zero returns during
the measurement window. Baseline idle workers never entered that wait and
kept emitting silence. The active control preserves cadence and nonzero PCM;
these short CPU samples do not establish a meaningful active-audio performance
change. The mixer executes its Linux sink branch; Android-specific sink idle
notification and Android's driver costs are outside this mixer measurement.

The AAudio comparison executes the production `drain` callback under a
controlled host driver with 50 opportunities, each 480 frames, across 500 ms.
The model ceases callbacks when production returns STOP. This is a host
simulation of the callback contract, not an Android callback trace.

| Controlled AAudio condition | Callbacks, baseline → fixed | Median callback-body CPU ms, baseline → fixed |
| --- | --- | --- |
| Opened with no audio | 50 → 0 | 0.139320 → 0 |
| Queued PCM followed by explicit idle | 50 → 2 | 0.146320 → 0.008860 |

Both versions deliver the final PCM buffer exactly. Fixed playback uses one
callback to drain it and the following empty callback to return STOP. CPU
samples include clock-sampling overhead and exclude Android's audio service,
hardware, thread scheduling and driver overhead.

Regression coverage also checks actual mixer wait/resume, queue refill,
explicit processing readiness, ordinary underrun continuation, asynchronous
STOP/restart, 100 restart cycles and error propagation. A concurrent sink test
pushes 40 real 480-frame blocks through ring wraparound/backpressure and checks
all 38,400 float samples before idle STOP. A heap-owned drained queue survives
simultaneous looping music, refills with correct PCM, releases sound references
on explicit stop, and retains ordinary nonqueue EOF cleanup. The pinned
baseline fails `--baseline`, `--baseline-mixer` and `--baseline-queue` at their
respective idle-start, paused-output and retained-queue assertions.

`python3 tests/android/background-playback.py` extracts the production Android
playback scheduling and visibility methods without changing their bodies. A
controlled Handler/runtime boundary checks 200 enabled hidden-session ticks
with advancing timestamps, one queued tick at a time, foreground restoration,
hiding again, explicit session end, stale callbacks and runtime detach. This
guards the existing background-session contract; it does not measure Android
service policy, wake locks, actual breathing progress or audible device output.
Its cancellation cases occur before runtime dispatch. The independent
[background race regression](../../android/background-races.md) covers already
dispatched commands and verifies the scheduling fix for gaps in that original
contract test, with a pinned pre-fix failure mode.

Other sources of wakeups include the following.

- `ZxActivity.RuntimeFrames` stops scheduling frames for hidden windows.
  Requested background playback honors explicit nearer deadlines, retains a
  50 ms interval for unknown work and sleeps when no work remains.
- `CheckedRuntime` starts 250 ms provider polling after an actual operation
  and repeats only while the exported `ServiceFrame` returns boolean true.
  Guest exports and requested operations were not measured here.
- The runtime HandlerThread blocks on its Looper. The 1 ms UI rendezvous loop
  exists only while a synchronous command is outstanding, not as an idle timer.
- Native nested edge-triggered epoll tests quiesced after one callback for
  unread data, hangup, and their combination. This excludes those tested Linux
  readiness cases, not every Android Looper/device interaction.
- Image tasks are finite queued decodes; core threads time out after 3 seconds.
  HTTP workers block on requested transfers; idle core workers expire after
  30 seconds. Each request's timeout task is canceled on completion. Remaining queued work
  and real network/device CPU were not measured.
- Alarm delivery uses Android AlarmManager/receivers, not a polling loop.
  Audio recording stops its callback at the requested limit. Requested audio,
  processing, timers, alarms, session ticks and draft flushing remain enabled.

These measurements establish removable idle audio work and a queue lifetime
bug. Baseline idle mixer CPU is about 0.11–0.13% of one host core, not the
roughly 2.13% implied by the owner's Pixel exit record (6380/300116 ms).
This does not reproduce or explain that kill, foreground lag, or the reported
phone playback failure. Per-thread Pixel CPU, installed binary/module
revisions, real audio driver callbacks, guest work and requested session state
remain unmeasured. No install, launch, capture, full app build or release was
performed; no app/module guest bodies were compiled by these host tests.
