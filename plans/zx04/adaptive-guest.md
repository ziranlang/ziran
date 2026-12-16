# Adaptive execution of pinned ZX04 guests

This experiment is explicit and limited to development builds. One downloaded
`.zx` image supplies the verified graph, initialization, portable execution
and native bodies. There is no downloaded native library, native code cache
or second initialization. Normal builds retain the portable guest path.

## Run it

Prepare the [signed ARMv7 dependencies](../../scripts/guest-llvm-android.md)
outside the checkout. Use the owning application's existing Android build
with a standard debug signing configuration and the embedded-app provider.

```sh
export ZIRAN_ANDROID_ABIS=armeabi-v7a
export ZIRAN_ANDROID_GUEST_PROFILE=1
# For the adaptive build only, also set this before invoking the build.
export ZIRAN_ANDROID_GUEST_LLVM=/tmp/guest-llvm-android
```

Profiling alone counts portable guest entries. The second setting includes
profiling, the shared LLVM emitter and a separate compiler library. The SDK
rejects other ABIs, the generic runner, nonstandard editions and unsigned
packages for the experiment. The adaptive build requires Android API 28.
Use a fresh build for each configuration. Keep the bundle's dependency
notices in the APK. Redistribution and channel review remain outstanding.

## What runs

`openPinnedEmbeddedFile` retains the existing digest, decoder, capability
and broker checks. The child starts with `interpreted = 1`. Only a successful
projected click, input, change, key down or pointer down opens the compilation
gate. Initializers, identity exchange, view projection and commands can record
heat, but cannot open the gate. The worker loads `libzxguest.so` and LLVM on
first admission. There is no compiler load or synchronous wait during open.

At protected call boundaries the guest owner considers at most 16 queued
candidates, ranked by observed call and backedge counts times body length.
The thresholds are eight calls or 64 observed backward jumps. Counters cover
the first 65,536 original functions. Later dynamic functions and async bodies
are ineligible. Each instance admits at most four distinct bodies, with one
worker across instances. Each snapshot holds 8–384 instructions, at most
2,048 operand words, 64 parameters and 1,024 slots each for locals and
registers. The output stream allows 512 KiB of IR. The cumulative 1.5 s
worker time budget gates admission and publication. A running LLVM pass can
finish after cancellation or the deadline. Its result cannot be installed.

The worker receives an independent copy of a verified function. It lowers
that copy with `compiler_llvm_body`, binds the packaged executor's helper
addresses and verifies the LLVM module. LLVM MCJIT targets the device CPU.
A 256 KiB reservation per body separates code and data pages. Finalization
seals text RX, data read-only, flushes the instruction cache and checks the
entry is in sealed text. The compiler engine and context are discarded on
the worker. Unused pages are returned. The library stays mapped in the host
process, so peak memory and APK cost matter even for tiny guest functions.

Only the guest owner publishes an entry, between protected calls. Existing
frames finish in place. New entries use the same closures, argument handling,
roots, register slots, globals, broker and exception machinery as packaged
LLVM bodies. Android memory pressure invalidates outstanding jobs and stops
publication at the next boundary. Close immediately cancels and removes
entries, including inside a broker. The owner retires mappings after child
disposal, including suspended tasks. A new open owns a separate profile and
cannot receive an old worker's result. Compiler errors stop further admissions
and are logged separately from close and pressure cancellation.

`ZXGuest` logs first acknowledged input, published function and module IDs,
worker time, text bytes, per-body entries on retirement and instance totals on
close. Counts are guest body entries, excluding host execution and internal
iterations executed by loop helpers. A cancelled job that has yet to return
has no elapsed time in the close record.

## Reproduce the independent execution check

Use the checkout's compiler, Clang and LLVM 19 on Linux, or the NDK compiler
and the same staged LLVM bundle as the Android app. Run each build and timed
comparison exclusively. `check.py` uses Python 3.11 or newer. On Android
pass the serial from live inventory. The test checks the physical serial,
runs in a unique temporary device directory and removes that directory.

```sh
out=$(mktemp -d)
sh tests/benchmarks/guest/build.sh "$out"
python3 tests/benchmarks/guest/check.py "$out" --pairs 3
python3 tests/benchmarks/guest/check.py "$out" --replacement

arm=$(mktemp -d)
GUEST_CC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/armv7a-linux-androideabi28-clang" \
  ANDROID_LLVM=/tmp/guest-llvm-android sh tests/benchmarks/guest/build.sh "$arm"
python3 tests/benchmarks/guest/check.py "$arm" --serial "$ANDROID_SERIAL" --pairs 3
python3 tests/benchmarks/guest/check.py "$arm" --serial "$ANDROID_SERIAL" --replacement
```

The host rejects a bad pin, checks each guest save against an independent C
calculation and rejects broker reentry. The test exercises a cold open with
no input, immediate close after the first click, recursion, exceptions after
saves, a changed callee, collection, a suspended promise, close during a
broker call, stale callbacks after reopening and memory pressure. It requires
compiled entries in the sustained adaptive run and identical combined counts
and saved outputs across modes. It prints SHA-256 digests, elapsed time and
process peak RSS from `VmHWM`. This test directly invokes projected callbacks.
Presentation and input latency require the separate Inner Breeze device run.

## Replacement and suspended native calls

`--replacement` alternates two verified images under the same installation
ID 12 times per mode. It tries a different image with the old pin first,
checks that the original still answers, triggers hot work and closes it.
After reopening with the new pin, the driver keeps the old button alive
through collection and invokes it before each of 32 new actions. Every
response must reflect only the replacement's own counter.

A separate process in each mode exercises two suspended calls. Test-only
linker wrappers observe the child and its real entry address. A projected
click opens the gate after 12 calls to `checkpoint`. The next invocation
runs on a guest task and suspends inside a callback, leaving the caller's
object and return address live during collection. In adaptive mode the test
requires a published native body and uses `mincore` to check the mapping.

- On pressure the owner removes the entry, retaining its code. Resolving
  the promise resumes the suspended call exactly once and returns 48.
- Closing with a pending promise discards the task without resuming it.

Both closes unmapped the native entry before the process exited. Calling
the retained button after closure had no effect. These checks passed in
both modes on Linux x86-64 and the Moto e6 play on 16 December 2026. Each
adaptive case entered `checkpoint` natively once. On the Moto its sealed
text was 260 bytes. The replacement image has SHA-256
`276d7ed6b1a95b3c6f0bfcbbf76abdd4989fabf73c8991c0e4b52c48c84ef3e0`.

## Direct guest measurements on 16 December 2026

Three alternating pairs ran on each target. Each timed pass made 240 clicks
with 12,000 iterations per click. Every save matched, including the callback
that closes the app. The final state was `240/90009`. The portable pass made
1,821 guest entries. The two adaptive counts sum to 1,821 in each pair.
The test host is native C. Reopening the measured image with `inspect --graph`
identified the four compiled guest bodies in module 0. In pair order, their
entry counts on the Moto were `update` (228, 233, 232), `visit` (246, 312,
258), `advance` (120, 137, 121) and `hostedCommand` (186, 195, 189).

| Target and pair | Portable ms | Adaptive ms | Portable / compiled entries in adaptive mode | Worker ms | Peak RSS KiB, portable / adaptive |
| --- | ---: | ---: | ---: | ---: | ---: |
| Moto e6 play 1 | 4754.224 | 950.861 | 1041 / 780 | 655.002 | 3508 / 52228 |
| Moto e6 play 2 | 4483.941 | 948.854 | 944 / 877 | 563.631 | 3568 / 52164 |
| Moto e6 play 3 | 4481.192 | 885.161 | 1021 / 800 | 577.011 | 3560 / 51932 |
| Linux x86-64 1 | 216.238 | 81.696 | 866 / 955 | 53.438 | 3300 / 63576 |
| Linux x86-64 2 | 217.269 | 58.816 | 675 / 1146 | 23.366 | 3292 / 63492 |
| Linux x86-64 3 | 221.783 | 57.230 | 676 / 1145 | 23.109 | 3336 / 63532 |

Median elapsed time fell from 4,483.941 to 948.854 ms on the ARMv7 device
and from 217.269 to 58.816 ms on Linux. Worker time overlaps guest execution.
Each process opened and closed the same image twice before the timed pass,
including a close immediately after input. This is a compute-heavy workload
with a large memory cost. It cannot establish a benefit for a short session,
UI responsiveness, performance relative to Wasm, or suitability for release.

SHA-256 of the measured image and test hosts before adding the separate
replacement driver follows.

```text
counter.zx       7edb5650c0281eb7249c931751453143a2af50e247b869f4565de053078c35cc
arm portable     3f75135dd514b1b9cf7e8bc16ec94ca46e540e2143e40dc73635b21c55d69538
arm adaptive     6fc8a8085cb78c6621c98344879c146cd453c20e0600b49d6cbfa10dfe05ae55
linux portable   ebfa26233ee2d52f06cd1107494cf800b23be63e93f4b94cd0575370b39f189d
linux adaptive   d6c1ff27ade4f5421462e4b3d46cb08bb1111a0ba4d63e5f9ea5bdf6d52a07e3
```

A separate check with the final [replacement driver](../../tests/benchmarks/guest/host.c)
used the same counter image and matched every save again. The Moto recorded
963 portable and 858 compiled entries, Linux 697 portable and 1,124 compiled.
The Moto's elapsed times were 4,639.683 and 1,230.806 ms, with peak RSS of
3,552 and 51,932 KiB respectively. The extra pair is outside the medians above.

```text
arm portable     9967a3b8437231b21317d8a621202ff368a42181972f0e505869d8e8ebe1d726
arm adaptive     d47d58c2edb8ce7b2dfff8bf2dc81c8bd0cd4ad53508b54c21e657a908f37781
linux portable   bf21f4774a545d80833f24193637b1fc57c7074b64218bbb0381c031eebde90f
linux adaptive   42da0ceaa00bbb7019fd0a10a3e17d2fe39ca5f197ac30e8ce34c211b677364e
```

## Inner Breeze on the Moto e6 play

The Android API 28 debug host downloaded the 4,752-byte Breeze Pacer
through its signed catalog and verified the publisher and digest. The
public catalog returned HTTP 404, so the debug build explicitly selected a
development catalog over a reverse ADB connection. The test disconnected
the server before restarting offline. The [host fixes](https://git.waozi.xyz/waozi/breeze/commit/3f10ad1a98e993bc7cf73f861982bf9afe2f8267)
cover Android catalog parsing and preservation of verified offline installs.

Both builds ran the same downloaded image. Concurrent host product changes
also changed the host image between builds. The complete app measurements
include this difference and cannot isolate a speedup from compilation.
The debug APK grew by 41,752,413 bytes, from 64,070,905 to 105,823,318.
There is no persistent compiled guest cache.

```text
Pacer            41f9567c39c2ff6c9c5cf92696a8081a08d864da12ebd9795b05eeac8d3ac56d
portable APK     744b0866b9a9f24bf062dd9f1bfacb0ffd6840f37463e5e05c837046b25c6c00
adaptive APK     ee0f0b32e99dee1b7395cddee5ec923e1e3efb39d451fa2863b3acbd2d4ad325
portable app.zx  1752f4bc396fab0de2c0cf25dec9e64817553e72504e8388080964c085d44906
adaptive app.zx  a62d301d0418e8ad0b9ddec27337f0c723bb41596620135b6ca5eacb4c065590
```

Each pair starts a fresh host process and navigates to Guests. Cold is
the first tap on Open, warm the second after closing the guest in the same
process. Each open includes one Complete round and one Close. Timing starts
at injected Android touch down, excluding host launch, navigation and the
earlier download. A pressed button can appear before the guest is visible.
For each action, match SurfaceFlinger submissions to the nearest Android
`gfxinfo` frame completion. Use the first actual presentation submitted
after synchronous touch up with draw start no more than 4 ms before touch
up returned. Separate screen captures check the displayed counter. These
latencies describe a frame associated with the action, without identifying
the pixels of every individual buffer.

### First series, debug builds 13 and 14

The [120 observations](adaptive-guest-opens.csv) contain 30 cold and 30
warm opens in each configuration. Each `*_us` time is in microseconds from
that tap, except `open_intervals_us`, which lists successive presentation
intervals within 500 ms of tapping Open. The battery temperature, Android
`am start -W` host time and post-close PSS are per pair and appear on both
rows. The measurements below are in milliseconds, with nearest-rank p95
and unrounded event timestamps used before summarizing.

| Event | Portable median / p95 / max | Adaptive median / p95 / max |
| --- | ---: | ---: |
| Host launch | 1,804.5 / 2,102 / 2,105 | 1,798.5 / 1,900 / 2,068 |
| Cold Open | 103.647 / 137.833 / 155.141 | 107.085 / 135.293 / 136.983 |
| Cold first input | 71.210 / 86.292 / 100.332 | 72.884 / 90.872 / 95.398 |
| Cold Close | 40.222 / 53.373 / 71.878 | 38.564 / 54.982 / 72.368 |
| Warm Open | 75.818 / 111.777 / 138.816 | 75.384 / 95.219 / 165.055 |
| Warm first input | 67.754 / 110.850 / 122.833 | 68.214 / 106.505 / 122.177 |
| Warm Close | 39.454 / 63.625 / 74.759 | 41.748 / 49.060 / 49.814 |
| Open frame interval, 90 per build | 34.655 / 52.122 / 121.422 | 34.683 / 52.050 / 103.849 |

All 360 actions had a corresponding presentation. Each short-session series
made 990 portable entries and zero compilation attempts. Median PSS after
closing both guests was 203,895.5 and 203,614 KiB. Cold input p95 increased
4.580 ms (5.31%), crossing the investigation threshold. Warm input p95 fell
4.345 ms (3.92%). Battery temperature ranged from 30 to 31 °C on build 13
and 31 to 32 °C on build 14. No compiler worker ran in these short sessions.

### First interaction, sustained use and reopening

A separate visual run used a fresh process, one tap, another 40 taps, Close,
Open and a final tap. The verified install retained its data as the device
runs proceeded. The portable counter went from 0 to 1 to 41, reopened at
41 and reached 42. The adaptive counter went from 143 to 144 to 184,
reopened at 184 and reached 185. Both made 83 broker calls then 3 on reopen,
with zero declines. The host recorded 5 ms and 3 ms respectively between
the first guest input and its completed action, excluding time before the
tap. These individual action timings do not include presentation.

The first acknowledged action in both modes had 15 portable and zero
compiled entries. The adaptive worker subsequently published three bodies
from guest module 0. Reopening Pacer's graph with `inspect --graph` gives
the names below. The totals exclude the host executable.

| Guest body | Function ID | Worker ms | Text bytes | Native entries |
| --- | ---: | ---: | ---: | ---: |
| `hostedView` | 4 | 643.688 | 1,704 | 35 |
| `completeRound` | 3 | 29.082 | 436 | 33 |
| `save` | 2 | 26.806 | 264 | 32 |

The portable instance made 258 portable entries. The adaptive instance
made 158 portable and 100 native entries. The next instance in both modes
made 15 portable entries and no compilation attempts. The counter and
broker history continued through publication.

The sampled peak PSS was 207,353 KiB portable and 252,833 KiB adaptive.
Process peak RSS was 233,000 and 269,344 KiB. In the adaptive process PSS
rose from 205,431 KiB just before sustained input to 252,833 KiB after the
first ten taps. Android attributed 43,640 KiB of that 47,402 KiB increase
to shared library mappings, which remained at 72,642 KiB after closing.
The device exposed only the aggregate for shared libraries. Retiring the
2,404 bytes of generated text does not unload the compiler libraries.

### Backgrounding and low memory

Another 40 consecutive actions followed by Home, resume and one more action
produced 102 → 142 → 142 → 143 in the portable run and 245 → 285 → 285 → 286
in the adaptive run. Both made 83 broker calls with zero declines. Guest
entry counts again matched at 258, including 100 native in adaptive mode.
Time from touch down to the first presentation submitted after touch up
was 49.245 / 66.149 / 76.227 ms portable and 46.611 / 66.024 / 91.661 ms
adaptive (median / p95 / worst). There was only one such presentation per
action. Gaps between deliberate taps are excluded from frame intervals.
Peak RSS rose from 230,664 to 269,424 KiB (16.80%). Peak sampled PSS rose
from 204,461 to 246,533 KiB (20.58%). Battery readings were 31 and 32 °C.

In a separate Android `RUNNING_LOW` notification test, Pacer started at
286, reached 296 with all three bodies published and reached 301 after
cancellation. The Android callback reached the guest owner. Subsequent
input and close succeeded, with 94 portable and 8 native entries, 31 broker
calls and zero declines. The test delivered the OS notification without
exhausting system memory.

### Android API floor

Build 14 ran on API 28, but `aapt2` preserved the host manifest's explicit
minimum of 21. The [packaging correction](https://git.waozi.xyz/ziran/ziran/commit/a423a9bcaf5dc5f313ecb3dd921d3c1750ef0c61)
raises the generated manifest minimum for the LLVM build and preserves
higher minimums. Link checks covered 21, 28, 32 and a missing declaration.
The package manager and `aapt2` both reported minimum 28 and target 36 on
build 15. Its installed APK matched the signed 105,405,594-byte build.

```text
build 15 APK     6359bbf6ec76c2c692834c98f6a40093abf4f617f5930c318d0ba59666920872
build 15 app.zx  2ae38f949c3b8b6b19a2c90f778ea29e2225eac6d52a1a7a00fd30f51e8b0a70
```

Keep this mode opt-in. The measured memory regression exceeds the 5% gate.
The compute-heavy example benefits from compilation. These data establish
no reliable speedup for Pacer. ARM64, channel approval and the production
catalog remain unverified.
