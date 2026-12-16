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
