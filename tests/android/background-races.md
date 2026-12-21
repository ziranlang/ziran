# Android background playback scheduling

`ZxPlaybackFrames` allows one pending or dispatched frame per active hidden
session. Every start or stop changes a generation number. The runtime checks
that number before entering the frame, and the UI checks it again before
scheduling another one. A command from an ended session cannot advance its
replacement. An already executing frame may finish, but its completion cannot
rearm a cancelled schedule.

The runtime samples monotonic uptime when it starts a frame. An explicit
runtime deadline keeps its absolute due time while the completion waits on
the UI queue. A negative delay sleeps until a wake. Ready work without a
future deadline keeps the 50 ms background interval. Native readiness and
an accepted playback configuration can wake a sleeping session. A wake
received during an outstanding frame is applied once when it finishes.

## Regression checks

Run these commands from the SDK root.

| Command | Coverage |
| --- | --- |
| `python3 tests/android/background-races.py` | Eleven scenarios using the production Activity methods, host adapter and scheduler |
| `python3 tests/android/playback-frames.py` | Fourteen deterministic scheduler cases, including stale completions, wake during dispatch and preemption |
| `python3 tests/android/background-playback.py` | Two hundred background ticks, foreground restoration, explicit End and detach |
| `python3 tests/android/frame-scheduling.py` | Foreground scheduling at 60, 90 and 120 Hz |

Use `--case NAME` with `background-races.py` to isolate a scenario. The
`--baseline` option reads the Activity at `51b82df35b77441e0b31c4bd94669bc9106007b2`
from local Git history. That comparison exits with status 1. The steady and
visibility controls pass. Seven cases reproduce old cancellation or timing
problems, and two more enforce sleep and wake behavior introduced by this change.

| Case | Required behavior |
| --- | --- |
| `ended`, `detached`, `restored` | Discard queued runtime work after End, detach or returning to the foreground |
| `restarted` | Prevent old commands from entering the next session |
| `inflight` | Keep a single owner while the runtime command is pending |
| `timestamp` | Sample the execution time even when dispatch waited 200 ms |
| `deadline` | Honor a deadline 10 ms away instead of waiting the full 50 ms |
| `native-wake`, `configure-wake` | Sleep with no pending work and wake on newly requested work |

The harness supplies the native delay and controls both queues. It cannot
establish phone audio continuity, Android service policy, wake-lock release
or end-to-end input latency. Verify these on the device with the current app.
