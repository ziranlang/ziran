# ZX04 delivery and performance criteria

The SDK supports the current [ZX04 wire specification](image.md) only. Keep
portable correctness, optimized execution, application speed and deployment as
separate outcomes. Passing one does not establish the others.

| Outcome              | Required evidence                                                                                                                  |
| -------------------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| Portable correctness | Save, reopen, verify and execute the actual frontend and shared-module image with matching exports, resources, effects and results |
| Optimized execution  | Identify the measured image, generated code, entered app and module bodies and interpreted versus compiled entries                 |
| Application speed    | Compare the same validated workload and participants in alternating pairs; retain raw samples and failures                         |
| Deployment           | Identify the committed, pushed, published or installed artifact and verify each requested target separately                        |

## Linux Shovey performance contract

Use the [production harness](../../tests/benchmarks/applications/shovey/README.md)
and the [current report](suites/shovey-current-20261216.md). The current default
Linux player uses ZX04 AOT. An explicit `--zx04-aot` selects the same mode.
The reference interpreter is a separately labeled measurement.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 \
  tests/benchmarks/applications/run --app shovey --platform linux --runs 7 \
  --zx04-aot --cpu-profile --campaign --output /tmp/shovey-candidate.json
```

1. Build the production Ziran player and stock LÖVE 11.5 with LuaJIT from the
   same game sources, assets and locked services. Verify LuaJIT is active. The
   stock participant runs the original Lua gameplay, event loop, rendering,
   audio and saves. Its shared-service bridge does not execute the game logic.
   Include bridge startup and resource costs.
2. Use the production execution mode and providers. Instrumented entries must
   follow the same compilation path and bind native code to their exact image
   digest. Record source, compiler, package, provider and toolchain hashes.
3. Use the same host, CPU policy, filesystem, private display, software GL,
   audio and synchronization settings. Alternate launch order. Each process
   receives a fresh home, save directory and runtime cache. Document page-cache
   conditions; exclude building and private display setup from execution time.
4. Include every process cost from launch through clean exit: verification,
   initialization, gameplay, result frames, rendering, writes and shutdown.
   Fix simulation time only. Preserve input, audio, write frequency and
   durability. Do not precompute outcomes, reduce work, delay writes beyond
   exit or add workload-specific compiler behavior.
5. Require all fourteen launches to pass the pinned scenario's complete checks:
   keys, moves, board and player state, win state, frame counts, result view and
   save digest. Validate a changed game scenario independently. Compare all
   176 campaign final boards separately when the campaign replay is requested.

### Decision procedure

A missing comparison, failed validation, unknown tier, mismatched work or
failed process makes a result invalid. Retain slow samples. For seven valid
pairs use the fourth sorted launch-to-exit sample on each side. The 2× target
is met only when twice Ziran's median is at most the same batch's LÖVE median,
without rounding before comparison. Otherwise the result is missed.

Compute derived spans within each run before taking medians. Nested timers
must not be summed twice. Subtracting measured writes is a diagnostic and
cannot establish pure CPU performance or predict another filesystem. Phase
replays, build cost, startup and warm execution remain separate measurements.

## Shared optimization gates

Preserve coercions, exceptions, callback ordering, debug hooks, aliases,
collection roots and language boundaries. Verify another consumer. Do not
weaken existing assertions or resource budgets to admit an optimization.
Report correctness independently from speed and coverage independently from
registered exports. Unsupported and unmeasured cases remain explicit.

Publish current complete captures with dates, revisions, checksums, raw samples
and scope. Historical wire specifications remain browsable in the
[version explorer](https://ziran-lang.org/zx#versions); retired commands and
implementation plans do not define current behavior. See the
[current implementation](README.md) and [measurement index](suites/run-status.json).
