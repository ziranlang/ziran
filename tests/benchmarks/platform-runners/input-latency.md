# Android input timing

Build a development APK with `ZIRAN_ANDROID_INPUT_TIMING=1` to enable the
Activity, checked-runtime publication and GPU queue diagnostic. The helper,
collector and production integration have focused desktop coverage.
See the [Jungle Moto measurements](../applications/jungle/README.md#shelf-input-timing-on-the-moto) for
device results. The existing `ZX_FRAME` format remains
independent and may be enabled separately.

This path samples `SceneView` gesture-up delivery, including the native tap
used by Breeze's End button. It does not sample touches intercepted by Android
text editors or key/IME delivery. Identify the exercised control and gesture
in each report. The receive bridge is taken before posting to the runtime;
event-to-receive includes Android delivery and UI-thread processing before
that point, rather than being a pure Android scheduler interval.

The diagnostic measures input event uptime through the successful EGL swap
return for the resulting captured scene. Swap return is a submission boundary;
it does not establish when SurfaceFlinger displayed or scanned out the pixels.
Use a platform presentation trace to measure those later boundaries. Device
resource shutdown and a screenshot receipt cannot substitute for this chain.

## Producer contract

All records use the `ZX_INPUT` logcat tag and the versioned tab-separated format
below. IDs and stamps are decimal integers. No coordinates, text, key values,
session identifiers or application content belong in the records.

| Record | Fields after `ZX_INPUT` and version `1` |
| --- | --- |
| `input` | Event ID, event uptime ms, receive uptime ms, monotonic-before ns, monotonic-after ns |
| `dispatch` | Event ID, dispatch-start ns, dispatch-return ns |
| `cpu` | Event ID, runtime thread CPU duration in ns during dispatch (optional) |
| `scene` | Unique capture ID, originating event ID, scene-publication ns |
| `submit` | Capture ID, submission ns |
| `swap` | Capture ID, EGL swap-start ns, EGL swap-return ns, status (`1` success, `-1` failure) |
| `drop` | Superseded pending capture ID, drop ns |

`dispatch_cpu_ms` measures CPU used by the dispatching thread. The samples
sit just inside the elapsed interval. Compare durations, allowing for clock
resolution. A gap can include blocking or preemption. It does not identify
which one occurred. Earlier traces and unavailable CPU clocks omit this field.

A `dispatch` record has six tab-separated columns.

```text
ZX_INPUT	1	dispatch	EVENT_ID	START_NS	RETURN_NS
```

The runtime owner records a publication only while that event's dispatch is
active. A later publication outside input dispatch clears this ownership.
Each immutable GPU capture gets its own ID, even when two captures read the
same publication. That ID must travel with its `GpuScene` through the pending
queue, including replacement/drop, render and swap. A surface redraw of an
existing scene may produce more than one swap record; the collector selects
the first successful swap for that capture.

The helper writes input and dispatch records after dispatch returns. Its
scene record carries the earlier publication stamp and is written when the
scene is captured. The existing single runtime owner guarantees capture and
submission occur after the dispatch return stamp. Cross-thread log output
order is irrelevant; the collector joins embedded IDs and stamps.

The default `ZIRAN_ANDROID_INPUT_TIMING=0` removes the native helper's types,
clocks, log calls and argument evaluation, and GPU correlation fields/work.
The Activity branch uses a compile-time Java constant, removing clock reads,
wrapper allocations and native timing calls. The APK build generates a
constant-enabled `InputTiming.java` only when explicitly requested. Both
direct/fdroid and gplay source staging use the same constant switch.

The submission stamp is taken on entering the GPU handoff, before its lifecycle
and queue locks. The drop stamp is taken while replacing the pending entry;
submit/drop logs are emitted after releasing those locks. Swap stamps bracket
the EGL call, and logging follows the measured interval. These diagnostics
still perturb instrumented executions; keep them separate from normal builds.

## Clocks and bounds

`MotionEvent.getEventTime()` uses uptime in integer milliseconds. Sample
`SystemClock.uptimeMillis()` between two `System.nanoTime()` calls at receive
and retain both monotonic stamps. Do not assume adjacent clock reads cannot
be preempted or convert one clock to another with an unchecked fixed offset.

Let `d = receive_uptime_ms - event_uptime_ms`, with bracket stamps `before`
and `after`. The event's monotonic timestamp is bounded by:

```text
low  = before - (d + 1) * 1_000_000
high = after  - (d - 1) * 1_000_000
```

This includes both millisecond quantization intervals and preemption during
the bridge sample. The collector reports event-to-swap bounds using the
opposite ends of this interval. It reports the monotonic stages separately:
receive-to-dispatch, dispatch duration, dispatch-return-to-submit,
submit-to-swap-start and swap duration. The submit-to-swap-start interval
includes queue wait and rendering; it is not a pure scheduler measurement.

## Collection and interpretation

The device coordinator owns endpoint resolution, the active workload and the
bounded collection from the exact package's PID. Retain installed APK version
and digest, portable-image digest, Android version, workload, build flag and
raw PID-filtered `logcat -v raw` output for the `ZX_INPUT` tag. Do not merge
processes or PID lifetimes. Capture must begin before the input and continue
through swap or an explicit drop; partial chains remain incomplete.

`input_latency.py` only reads saved logs. It performs no device actions and
does not independently verify caller-supplied package, PID or APK identity:

```sh
python3 tests/benchmarks/platform-runners/input_latency.py \
  --log INPUT_LOG --output RESULT_JSON \
  --package EXACT_PACKAGE --pid EXACT_PID \
  --apk-sha256 INSTALLED_APK_SHA256 --image-sha256 IMAGE_SHA256
```

Keep actual inputs and results in the owning benchmark's normal location.
The report records a streaming SHA-256 of the preserved raw log. It retains
every event outcome rather than silently filtering unsuccessful inputs:

- `presented`: a matching captured scene has a successful EGL swap return.
- `dispatch_only`: dispatch returned but this log contains no correlated
  capture. This does not prove the app published no scene.
- `incomplete_dispatch`: an input record has no dispatch-return record.
- `not_presented`: a captured scene was unsubmitted, superseded, failed at
  swap or has no swap record in this capture window. Per-scene outcomes retain
  that distinction.

A successful later frame for another input never completes an earlier input.
Orphan scene IDs, duplicate identities, failed clock order and malformed
records fail collection. A record budget bounds memory and a single-pass
grouping avoids quadratic event-to-scene joins. The CLI requires at least one
correlated presented input by default; insufficient samples retain the report
and exit unsuccessfully. Synthetic tests are not measurements of phone speed.

## Focused checks

```sh
python3 tests/android/input-timing.py
python3 tests/android/input-timing-production.py
```

The test compiles the actual native helper with timing enabled and disabled,
feeds its emitted records through the actual collector, verifies distinct IDs
for repeated captures and queue supersession, and checks the disabled binary
has no timing clock/log references or evaluated timing arguments. Independent
parser cases exercise cross-thread output order, missing stages, failed swaps,
clock sampling preemption, duplicate/malformed records and record limits.

The production check uses real JNI begin/end and `platform_apply` bodies and
the real GPU submit/draw bodies on the shared executor. A condition gate
replaces physical presentation and verifies that two successful scene IDs and
one superseded ID reach the collector correctly. Error-checking queue locks
verify the logger is called after their release. It compiles actual Android
provider C to optimized LLVM IR for ARMv7 and ARM64 at API 21, comparing disabled
IR with the pre-instrumentation implementation (only assertion source-line
constants are normalized). It compiles the full Java Activity in both modes
and checks bytecode for absent/present timing calls. A wrapper test verifies
that dispatch remains deferred, end runs on exceptions and the original
exception is preserved. No shared compiler or APK build is involved.
