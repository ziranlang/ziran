# Adaptive execution of pinned ZX04 guests

This experiment is explicit and limited to development builds. One downloaded
`.zx` image supplies the verified graph, initialization, portable execution
and native bodies. There is no downloaded native library, native code cache
or second initialization. Normal builds retain the portable guest path.

## Run it

Prepare the [signed Android dependencies](../../scripts/guest-llvm-android.md)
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
accepts `armeabi-v7a` and `arm64-v8a` for this experiment. It rejects the
generic runner, nonstandard editions and unsigned packages. The adaptive
build requires Android API 28.
Use a fresh build for each configuration. Keep the bundle's dependency
notices in the APK. Redistribution and channel review remain outstanding.

### Android target checks

For ARM64 prepare the bundle with `--abi arm64-v8a`, select
`ZIRAN_ANDROID_ABIS=arm64-v8a` and use `aarch64-linux-android28-clang`
for the independent host below. Its build script selects the matching
bundle from the NDK compiler target. Both ABIs use the same guest compiler,
shared graph and runtime. Selecting an ABI without its bundle fails the build.

NDK 28.2.13676358 linked the compiler plugin for both architectures. A
separate link included all seven dependencies with `--no-allow-shlib-undefined`
against the API 28 system libraries. The ARM64 objects have 16 KiB load
segment alignment. The ARMv7 plugin and LLVM hashes matched build 19. The
ARM64 link produced the following SHA-256 values.

```text
libzxguest.so    c59b37c622709d0fb86103973cbafff2035cfc98252406893eddd624d8300750
libLLVM.so       41ff6ba2dffef52687bdf7b4333af4dbb1b03c1c31b9f9a257a33c13137a817e
```

The independent ARM64 build also produced AArch64 ELF executables for
both modes and the compiler plugin using the API 28 NDK target. These
checks establish dependency and link compatibility. Physical ARM64
execution, memory protections and presentation measurements remain open.
All Android execution measurements below came from the ARMv7 Moto.

## What runs

`openPinnedEmbeddedFile` retains the existing digest, decoder, capability
and broker checks. The child starts with `interpreted = 1`. Only a successful
projected click, input, change, key down or pointer down opens the compilation
gate. The owner counts entries and backward jumps from open, and starts
tracking hot bodies after the first successful input returns. Neither open
nor the first input starts a compiler job. Each further protected call
starts a new count of guest entries and backward jumps. The worker loads
`libzxguest.so` and LLVM only on admission.

At protected call boundaries the guest owner considers at most 16 queued
candidates, ranked by observed call and backedge counts times body length.
A body needs eight calls or 64 observed backward jumps. Until the first
publication, it must also run at or after the 64th entry or backward jump
within a single host dispatch. This keeps a long series of cheap taps from
loading the compiler. It uses the existing counters without reading the
clock on every call. Counters cover the first 65,536 original functions.
Later dynamic functions and async bodies are ineligible. Each instance
admits at most four distinct original function IDs, including dependencies,
with one worker across instances. Admission lasts for the instance lifetime;
failed or cancelled work does not reopen the ID budget. Each snapshot holds
one root and optional scalar dependencies, sharing the existing limit of
384 instructions, 2,048 operand words and 64 parameters. The root retains its
8-instruction minimum. Each function has at most 1,024 slots each for locals
and registers. The output stream allows 512 KiB of IR. The cumulative 1.5 s
worker time budget gates admission and publication. A running LLVM pass can
finish after cancellation or the deadline. Its result cannot be installed.

The owner copies a bounded group from the verified graph, starting with the
admitted root. Optional dependencies have synchronous, capture-free signatures
with one to eight Number parameters. The snapshot owns all instructions,
operands and parameters. Original function IDs stay separate from local LLVM
symbol ordinals. The worker receives no runtime, heap or live global pointers.
It lowers the group with `compiler_llvm_guest`, binds the packaged executor's
helper addresses and verifies the LLVM module.

The shared emitter uses a direct scalar entry only when its register facts
prove every argument is a Number and the arity matches exactly. Positional
arguments cross that internal LLVM boundary as doubles. Results cross as
doubles only when the shared control-flow proof establishes Number at every
return; other results remain boxed. Frames and roots use the same managed
slots, depth checks, debug returns and safepoints as ordinary execution.
Snapshot global bindings supply candidate identities. Every optimized call
checks its live capture-free closure against the original function ID, so
replacements and early reads keep the ordinary CALL semantics. Calls outside
the admitted group continue through the existing executor. LLVM MCJIT targets the device CPU.
A 256 KiB reservation per compilation group separates code and data pages.
Finalization seals text RX, data read-only, flushes the instruction cache and checks the
entry is in sealed text. The compiler engine and context are discarded on
the worker. Unused pages are returned. The library stays mapped in the host
process, so peak memory and APK cost matter even for tiny guest functions.

Only the guest owner publishes the root entry, between protected calls.
Its single retained mapping owns the entire group. Dependencies become ordinary
published roots only through their own later admission. Existing frames finish
in place. New entries use the same closures, argument handling,
roots, register slots, globals, broker and exception machinery as packaged
LLVM bodies. Android memory pressure invalidates outstanding jobs and stops
publication at the next boundary. Close immediately cancels and removes
entries, including inside a broker. The owner retires mappings after child
disposal, including suspended tasks. A new open owns a separate profile and
cannot receive an old worker's result. Compiler errors stop further admissions
and are logged separately from close and pressure cancellation.

`ZXGuest` logs first acknowledged input, published function and module IDs,
worker time, text bytes, ordinary root entries and typed entries by original
function ID on retirement, and instance totals on close. Each typed entry is
attributed to its retained root group, including when the same dependency has
also been published separately. Counts are guest body entries, excluding host
execution and internal iterations executed by loop helpers. A cancelled job that has yet to return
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

The Linux group regression uses two independent images, each with two nonzero
root IDs and a shared scalar dependency. Build it with the current compiler:

```sh
groups=$(mktemp -d)/groups
ZIRAN_COMPILE="$PWD/build/ziran-compile" \
  bash tests/benchmarks/guest/build_groups.sh "$groups"
python3 tests/benchmarks/guest/check_groups.py "$groups"
python3 tests/benchmarks/guest/check_counts.py
```

It changes a live callee after snapshotting and again after publication. Each
generated root and its portable body must match an independent C calculation.
The check records emitted IR, original IDs, ordinary entries and typed entries
attributed to their owning mapping. Cancellation removes future entries while
both mappings survive until runtime disposal and explicit guest release.
The snapshot unit in `tests/benchmarks/guest/snapshot.c` separately checks owned
storage, aggregate budgets, short scalar dependencies, the original-function
admission limit and mapping lifetime; it does not execute generated code.

## Replacement and suspended native calls

`--replacement` alternates two verified images under the same installation
ID 12 times per mode. It tries a different image with the old pin first,
checks that the original still answers, clicks again to trigger loop work
and closes it. After reopening with the new pin, the driver keeps the old
button alive through collection. It invokes the stale button before each
of 4,096 new actions on the first replacement and 32 on each subsequent one.
Every response must reflect only the replacement's own counter. The cheap
replacement callbacks must never initiate compilation.

A separate process in each mode exercises two suspended calls. Test-only
linker wrappers observe the child and its real entry address. A projected
click opens the gate. A burst of 64 `checkpoint` calls then makes this
straight-line function eligible. Its next invocation runs on a guest
task and suspends inside a callback. Its object and return address stay
live during collection. The adaptive test requires a published native
body and uses `mincore` to check the mapping.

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

The original measurements and installed Breeze runs below used the earlier
admission rule. The [comparison of admission rules](#comparison-of-admission-rules)
uses separate temporary processes.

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

### Shared emitter recheck

After the [operand changes](https://git.waozi.xyz/ziran/ziran/commit/1fb17fb1281377b8741f3361a06eaaf38c5149f0)
and [numeric lowering update](https://git.waozi.xyz/ziran/ziran/commit/cedef899e9c689d201d6c6199464d30173c23393),
the direct guest check passed on both targets again. The emitter's Git blob
was `49c69cf882d769fbac6651cdf6e7179ad77b1941`. The replacement and suspended
return cases also passed. These single pairs are separate from the original
three-pair comparison.

| Target | Portable ms | Adaptive ms | Adaptive portable / native entries | Peak RSS KiB, portable / adaptive |
| --- | ---: | ---: | ---: | ---: |
| Moto e6 play | 4,702.424 | 957.210 | 1,064 / 757 | 3,652 / 51,412 |
| Linux x86-64 | 213.136 | 57.915 | 673 / 1,148 | 3,216 / 63,600 |

```text
arm portable     1055647e7e469ec3c6eaa2cab8ce85acbc1a1116d8295a5d05f89e9940066303
arm adaptive     fd503615a4010f8c62994c534d82b8edb9278fcbd7ee7d7f8d196090c455c180
linux portable   fff61eb888090d7e8254ad129f7140739ce203d7f85afc967cda58ce73259a24
linux adaptive   e1c193c659824c9df3e52e4dd519cf6b1b80f76b52521c613c19fbcfed97cdb3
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

Run `python3 tests/benchmarks/guest/check_opens.py` to check the 240
recorded observations. The [checker](../../tests/benchmarks/guest/check_opens.py)
validates pairing, guest counters and presentation timing, recomputes medians
and nearest-rank p95 values, and reports regressions above 5%. It reads the
CSV without starting the app or issuing any input.

### First series, debug builds 13 and 14

The [first 120 observations](adaptive-guest-opens.csv) contain 30 cold and 30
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

### Repeat with identical host and guest images

The repeat reversed the order, starting with adaptive build 17. Portable
build 18 and the final adaptive build 19 contained the same `assets/app.zx`.
The Android bytecode and every native library in builds 17 and 19 matched
byte for byte, including the compiler plugin. Both carried all 12 files
from the staged notices directory. The portable package omitted the plugin
and its dependencies. Build times from the build script were 55, 49 and
54 seconds respectively. Builds 17 and 19 were 105,364,634 bytes each.
Build 18 was 63,620,413 bytes, a difference of 41,744,221 bytes.

```text
host app.zx      c9c7d827ac290f90fbb017d9141b9affb5e8b319450dce6c3ca7ba178d65d243
build 17 APK     7c256ae3854f4d18cc6862623f057b89697c48fcfada0ee868b8d388ddd50c2e
build 18 APK     142f96c415235f13b89a36cf3270f0e8bfd44c9cdda39d14fbadbaaaba796398
build 19 APK     12a912dfcb9d1244cb0d790763bb812039356400e30031d500f3de2ba216eb71
libzxguest.so    191d0a4aef867d2e50b3b4da894e0cf6a5c5a36aef3d91ea215b2434885999e3
libLLVM.so       3ddcb7e1ca0395e08d6b0dfabfaf70b84a675f31f14b583106ee06a320c56983
```

The visual check ran before each series of 30 pairs. The adaptive guest
showed 343 → 344 → 384, reopened at 384 and reached 385. The portable guest
showed 486 → 487 → 527, reopened at 527 and reached 528. Each first action
used 15 portable entries. Both hosts observed 83 broker calls, then 3 after
reopening, without a decline. Both instances made 258 entries before close
and 15 after reopening. Build 17 ran 100 of the first 258 natively, including
35 calls to `hostedView`, 33 to `completeRound` and 32 to `save`. Compilation
took 541.317 ms on the worker. The second open used only portable entries.

### Presentation with identical images

The [second 120 observations](adaptive-guest-opens.csv) use build numbers 18
and 17. All 360 actions had a matching presentation. Maximum absolute skew
between the matched Android frame completion and SurfaceFlinger submission
was 3.533 ms portable and 1.002 ms adaptive. Each mode logged 990 portable
entries, no native entries and no compilation attempts. All 60 one-action
sessions in each mode closed before a worker was needed.

| Event in ms | Portable median / p95 / max | Adaptive median / p95 / max |
| --- | ---: | ---: |
| Host launch | 1,808.5 / 1,888 / 2,058 | 1,798 / 1,858 / 1,988 |
| Cold Open | 95.526 / 134.034 / 134.845 | 94.160 / 133.631 / 134.380 |
| Cold first input | 69.827 / 75.466 / 80.052 | 70.315 / 80.508 / 81.971 |
| Cold Close | 47.149 / 50.881 / 64.334 | 41.341 / 50.971 / 51.240 |
| Warm Open | 68.459 / 85.956 / 95.894 | 63.839 / 93.687 / 95.331 |
| Warm first input | 59.676 / 77.829 / 79.021 | 61.561 / 86.175 / 109.973 |
| Warm Close | 39.315 / 45.286 / 45.698 | 39.766 / 49.962 / 67.757 |
| Open frame interval, 90 per build | 34.638 / 52.048 / 104.291 | 34.636 / 51.967 / 52.059 |

Input p95 rose 5.042 ms (6.68%) cold and 8.346 ms (10.72%) warm. Warm Open
and Close p95 rose 7.731 ms (8.99%) and 4.676 ms (10.32%). Open frame
interval p95 fell 0.081 ms (0.16%). Median PSS after closing both instances
was 203,312.5 KiB portable and 205,092.5 KiB adaptive.

The adaptive battery reading stayed at 32 °C. Portable pairs 1–19 recorded
32 °C, then 33 °C. Comparing just pairs 1–19, cold input p95 rose from
80.052 to 81.971 ms (2.40%) and warm input from 79.021 to 109.973 ms
(39.17%). With 19 observations nearest-rank p95 is the maximum. In the
slowest warm adaptive action, pair 16, the frame was submitted at 58.061 ms
and waited 51.912 ms for presentation. The full-series warm input p95 in
pair 5 spent 62.383 ms through touch up and 23.792 ms after it. Neither
sample overlapped compilation. These runs show a latency regression under
the measured conditions. They do not establish its cause.

### Sustained interaction with identical images

In a fresh process, the portable counter went from 588 to 628 in 40 taps,
remained at 628 across Home and resume, then reached 629. Adaptive went
from 445 to 485, resumed at 485 and reached 486. These starting values also
confirm all 60 single-round increments in each preceding series. Both runs
made 83 broker calls with no declines. The portable build ran all 258 guest
entries portably. The adaptive build ran 157 portably and 101 natively,
including 36 in `hostedView`, 33 in `completeRound` and 32 in `save`. The
three compilations took 235.731, 35.453 and 33.631 ms on the worker.

Each of the 40 actions per build had one matching presentation after touch
up. The maximum frame completion to submission skew was 1.104 ms. The
first tap was slowest in both runs. It took 64.140 ms portable and 92.367 ms
adaptive through touch up. The battery read 33 °C before the first portable
batch and 32 °C at all other samples in both runs.

| Measurement | Portable | Adaptive | Change |
| --- | ---: | ---: | ---: |
| Tap to presentation median, ms | 47.214 | 47.096 | −0.25% |
| Tap to presentation p95, ms | 66.658 | 65.733 | −1.39% |
| Tap to presentation worst, ms | 85.302 | 129.905 | +52.29% |
| Peak sampled PSS, bytes | 209,238,016 | 252,720,128 | +20.78% |
| Peak process RSS, bytes | 243,539,968 | 274,915,328 | +12.88% |

The adaptive PSS increase after ten taps was 46,617 KiB, of which shared
library mappings accounted for 43,955 KiB. After close those mappings still
occupied 43,833 KiB more than before input. The portable increase for the
same mappings after close was 23 KiB. Process peak RSS includes launch.

<details>
<summary>Measured tap to presentation times in microseconds</summary>

Each line corresponds to a batch of ten consecutive taps. The action after
resume is excluded.

```text
portable 85302 49548 47958 36531 51443 41477 51971 38337 34278 47262
portable 47581 56908 59683 46861 49782 36395 48232 39785 35118 65897
portable 74448 34775 46360 66658 47418 38645 33292 45568 38893 47166
portable 39166 48342 38286 34484 47671 52171 36739 49198 51499 41202
adaptive 129905 65733 50330 44217 52012 45117 36716 47884 53388 64146
adaptive 53887 44660 35210 46560 40893 52356 45187 51799 50549 45516
adaptive 46938 39195 48761 51972 54797 47255 38489 48406 40674 36236
adaptive 60173 39182 50091 38492 33174 46369 39026 68991 46491 50237
```

</details>

### Build 19 after the matched series

The Moto installation of `xyz.waozi.inbe.debug` matched the signed build 19
hash above. The package manager reported minimum API 28 and target
36. With the catalog server disconnected, **Apps → Guests → Breeze Pacer →
Open** displayed 629 rounds. The first action reached 630 with 15 portable
entries and no native entries. Another 40 actions reached 670. Reopening
showed 670 and the next action reached 671. The broker accepted 83 calls
and then 3. Across the first instance, the guest ran 158 entries portably
and 100 natively (35, 33 and 32 for the same three bodies). Compilation took
434.041 ms in total. Reopening ran 15 portable entries and started no worker.

### Download and replacement on ARMv7

The [Breeze host change](https://git.waozi.xyz/waozi/breeze/commit/1747e680c4f01e113560474df463b1a313736432)
retains the installed image while it streams a candidate. It uses the
pinned loader for both verification and the running instance. The host checks
the ID and display name and saves the record before showing the guest.
It records transfer and staging separately. Build 21 upgraded the debug package in
place on the same Moto. The installed bytes matched the signed APK. The
compiler plugin and LLVM hashes matched build 19. The host image changed,
so this run is separate from the matched timing series.

```text
build 21 APK     d109f352483975bfe86679d495198866416b13ea0023a47c77be10df415ede37
host app.zx      396a4101976062750860558acba862e7dfcd6f87a5a0e16f3e6e0ac2f6f55d66
updated Pacer    3c733d8fff35f5ada7b330efa00caa80a968ee2f5d9fb736b3eee95cc66e77bd
```

The phone rejected an invalid catalog signature, duplicate and reserved
IDs, a short response, an altered image, a signed malformed image and an
incorrect display name. Force-stopping the host halfway through the transfer
left the original Pacer available offline at 671. The same state survived
the rejected updates. A signed catalog that omitted Pacer blocked opening
it even after an offline restart. A signed re-listing restored access.

A version-only update with identical bytes showed 671. The next signed
version had no broker grant. Its single load was declined and it showed
zero. Restoring access with the new Pacer image showed 671 again. The
update moved the two exported function declarations without changing the
counter behavior. Rotation to landscape and back preserved the process and
count. The next round reached 672. The guest closed with one compilation
attempt and no publication. The original signed image reopened at 672.

| Signed update | Download ms | Staging ms | Open ms | View ms | Mount ms | Visible rounds | Declined loads / requests |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Version only | 79 | 57 | 1 | 13 | 122 | 671 | 0 / 1 |
| Grant removed | 85 | 47 | 2 | 16 | 132 | 0 | 1 / 1 |
| New image and restored grant | 74 | 63 | 2 | 16 | 115 | 671 | 0 / 1 |
| Original image restored | 81 | 40 | 2 | 15 | 118 | 672 | 0 / 1 |

Each row records one download over a signed development catalog and a
loopback connection to the test server. Download includes host polling
through the last chunk. Staging includes the workspace commit, pending
marker and copy to the private library. Open, view and mount are elapsed
times from the start of the pinned open. Mount records a layout tick.

### Offline open and input on build 21

With the server disconnected, the first open in a fresh Breeze process
showed 672. One tap reached 673 and another 40 reached 713. The new
instance in the same process showed 713 and advanced to 714. The following
times run from touch down to SurfaceFlinger presentation, using the same
frame association as the matched series. Each cell is one observation.

| Open | First guest frame ms | First acknowledged round ms | Close ms | Broker calls | Declined |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cold | 106.178 | 115.422 | 58.193 | 83 | 0 |
| Warm | 75.092 | 56.272 | 53.249 | 3 | 0 |

The log recorded the first actions at 22:23:59.291 and 22:24:40.876 UTC on
16 December 2026. Both ran portably. The counters at acknowledgement were
15 and 12 portable entries respectively. The first instance closed with
159 portable and 99 compiled entries. The three published bodies accounted
for 34 in `hostedView`, 33 in `completeRound` and 32 in `save`, with
721.260 ms cumulative worker time. All three retired at close. Reopening
ran 15 portable entries in total with no compilation attempt.

Across 18 process memory samples, PSS was 219,259 KiB before the cold
open, 221,444 KiB after one tap and 267,860 KiB at peak.
After the first and second closes it was 265,215 and 264,486 KiB.

## Comparison of admission rules

On 16 December 2026 the Moto e6 play ran three builds of the same direct
provider test in rotating order. Each sample used a fresh process. The
previous adaptive build counted calls from open. The revised build starts
tracking hot bodies after the first input and also checks the amount of
work in the current host call. All three used the pinned Pacer image above,
the same embedded provider and matching broker replies. The temporary
executables and libraries were removed after verification.

A temporary Pacer driver projected three initial views. Each click had to
send the input event, save both counters and project the expected round.
The first callback returned after 15 portable entries in every mode. No
compiler loaded during these 120 first actions per mode. Times below are
medians and nearest-rank p95 in milliseconds. The second row includes the
callback and the next view projection. Neither row measures Android touch
delivery or frame presentation.

| First action | Portable | Previous adaptive | Revised adaptive |
| --- | ---: | ---: | ---: |
| Callback | 0.528 / 0.679 | 0.526 / 0.669 | 0.521 / 0.657 |
| Through projected count | 0.836 / 1.110 | 0.861 / 1.041 | 0.838 / 1.074 |

Relative to the previous adaptive rule, callback p95 fell 0.012 ms but
p95 through projection rose 0.033 ms. Both revised p95 values were below
the portable measurements. These small differences do not establish a
consistent first-action speedup.

The 41-action test ran six times per mode, with 50 ms between actions. The
1,024-action test ran twice per mode, with 3.8 ms between actions. Active
time sums each callback through projection and excludes deliberate pauses,
forced collections and memory sampling. The table gives medians. Peak RSS
comes from `VmHWM`. The 41-action test sampled PSS after actions 1, 11,
21, 31 and 41 and again before close. The short and long runs used 83 and
2,049 broker calls respectively.

| Workload and measure | Portable | Previous adaptive | Revised adaptive |
| --- | ---: | ---: | ---: |
| 41 actions, active ms | 32.366 | 32.285 | 33.068 |
| 41 actions, portable / native entries | 258 / 0 | 171 / 87 | 258 / 0 |
| 41 actions, peak RSS KiB | 3,714 | 51,474 | 3,742 |
| 41 actions, largest sampled PSS KiB | 1,542 | 48,079 | 1,574 |
| 1,024 actions, active ms | 594.372 | 586.282 | 595.190 |
| 1,024 actions, portable / native entries | 6,156 / 0 | 3,320 / 2,836 | 6,156 / 0 |
| 1,024 actions, peak RSS KiB | 3,732 | 51,714 | 3,696 |
| Counter, 240 actions, ms | 4,474.925 | 857.229 | 884.387 |
| Counter, portable / native entries | 1,821 / 0 | 1,020.5 / 800.5 | 1,009 / 812 |
| Counter, peak RSS KiB | 3,594 | 51,926 | 52,070 |

Against the previous adaptive build, median peak RSS fell by 92.7% at 41
actions and 92.9% at 1,024. Median active time rose 2.4% and 1.5%
respectively. These are process measurements of the isolated provider.

An earlier trial weighted the accumulated call count by function length.
It avoided loading LLVM at 41 actions but compiled three bodies in the
1,024-action test. Its peak RSS reached 51,396 KiB. With the revised rule,
neither Pacer workload admitted a job. Both adaptive builds compiled the
counter loop. All six runs per mode matched the five output states and
entry totals. The revised build ran 792–1,147 of the 1,821 sustained entries
natively. Fractional medians average the two middle samples.
The revised counter took 80.2% less time than portable execution
and 3.2% more time than the previous adaptive build. Compiling still carries
the shared library cost.

Linux x86-64 also passed both Pacer workloads and the counter. The six
counter runs per mode had median times of 219.033, 60.004 and 59.819 ms
in the same order. Replacement and suspended return checks passed on Linux
and the Moto. Linux address and undefined behavior sanitizers also passed.
The direct tests exclude touch handling, rendering, presentation and
other costs of running the full Breeze host.

## Decision

Keep adaptive execution opt-in. The earlier app runs exceeded the 5%
investigation threshold for input latency and memory. Direct tests now
show that Pacer avoids the compiler load. A matched Breeze build still
needs cold and warm presentation measurements before changing the default.
The compute workload benefits from compilation but still pays for the
shared libraries. There is no reliable speedup for Pacer or comparison
to Wasm. The Moto is ARMv7 only. Physical ARM64, production catalog
availability and channel approval remain open. The production catalog URL
returned HTTP 404 during the development checks.
