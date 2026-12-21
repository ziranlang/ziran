# Android input timing

Implementation status: the native timing helper and offline collector have
focused desktop coverage. Activity, scene publication and GPU queue integration
await the shared Android source-read hold. No device latency has been measured
with this path. The existing `ZX_FRAME` format remains independent.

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
| `scene` | Unique capture ID, originating event ID, scene-publication ns |
| `submit` | Capture ID, submission ns |
| `swap` | Capture ID, EGL swap-start ns, EGL swap-return ns, status (`1` success, `-1` failure) |
| `drop` | Superseded pending capture ID, drop ns |

For example, a `dispatch` record has six tab-separated columns:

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

The native helper's default `ZIRAN_ANDROID_INPUT_TIMING=0` removes its types,
clocks, log calls and argument evaluation. The opt-in producer integration
must also compile out Java clock reads, token allocations and native timing
calls, plus GPU correlation fields and queue work. The helper check alone is
not evidence that those integration requirements have been met.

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
```

The test compiles the actual native helper with timing enabled and disabled,
feeds its emitted records through the actual collector, verifies distinct IDs
for repeated captures and queue supersession, and checks the disabled binary
has no timing clock/log references or evaluated timing arguments. Independent
parser cases exercise cross-thread output order, missing stages, failed swaps,
clock sampling preemption, duplicate/malformed records and record limits.
