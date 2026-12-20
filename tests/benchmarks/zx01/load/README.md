# What does the compact image cost to load?

This study loads the same twelve graphs in two Linux hosts:

- **control** is the pinned word-format host from the design study. It is the
  execution study's SDK `c50d002f4` with compiler `f5c28ba`, and it reads
  four-byte instruction words with feature word `0`.
- **production** is built from a committed SDK revision and exactly the
  runtime, specification, compiler and module revisions it pins. It reads
  compact instructions with feature word `1`.

The control inputs are the design study's word-format images.
[`recode.c`](recode.c) writes each of them in production bytes with the
production encoder, `zx01_encode_instruction` in `wire.h`. It leaves the graph
unchanged. The historical inspector supplies each function's range. All twelve
results equal the bytes the design study measured, apart from feature word `1`.
`prepare.py` records that in `inputs.json`.

`check` verifies every input hash. It loads each input eagerly and as a
resident image in both hosts. Four workloads must print their recorded output.
Each host must reject the other's feature word. Both hosts must draw the
recorded counter label pixels on a private X server.

## Results

The timed run has not been recorded yet. A completed `run` writes
`medians-32.json`. That file will be saved here as `production-results.json`
and summarized in this section. The checks above passed on 2026-12-20 for SDK
`4856bf0ef`. That revision pins compiler `ae5eea1`, runtime `b020183` and
specification `fbbf533`.

## How to reproduce

Use the execution study's `prepare` folder and a prior load-study folder, both
outside the checkout. The prior folder supplies the control host, the
word-format images and the design study's candidate hashes. A new third folder
receives the production host and inputs. These commands start at the SDK root.

```sh
base=tests/benchmarks/zx01
execution="$HOME/Recovery/zx01-execution"  # execution.py prepare
baseline="$HOME/Recovery/zx01-load"        # prior load-study folder
work="$HOME/Recovery/zx01-production-load"
python3 -B "$base/load/prepare.py" "$execution" "$baseline" "$work" HEAD
python3 -B "$base/load/run.py" check "$work"
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 python3 -B "$base/load/run.py" run "$work" 32
```

`prepare.py` archives the named SDK revision, defaulting to `HEAD`. It also
archives the runtime, specification and compiler gitlinks of that revision. It
archives the modules that the compiler's `sdk.lock.json` names and the native
host modules, at the SDK's own gitlinks. Then it builds `probe.c` and
`ziran-ui` there with the SDK Makefile. It never uses the checkout's `build/`
directory.

`run` alternates host order and cache state and pins the process to one
allowed CPU. It starts a fresh process for each sample. Only the input file's
pages are conditioned and verified by `mincore`, so host binaries and shared
libraries can stay warm. Load runs from opening the file to the return of the
selected loading API. Resident mode keeps the mapping. Peak memory is Linux
`VmHWM` before disposal. The workload `total` excludes process creation.
Counter `ready` includes process creation and ends at the expected label
pixels. `click` ends when the new label matches. Each `medians-N.json` entry is
`[control median, production median, median paired change, lower, upper]`. The
bounds are pointwise 95% sign-test intervals on the paired change. A positive
time change means slower. Timings are nanoseconds, and memory is in KiB.

## Design-study candidate, 2026-12-20

The design study measured a benchmark-only patch of the then-current reader
instead of production. See [candidate-results.json](candidate-results.json),
and the method at
[commit `0fc762578`](https://git.waozi.xyz/ziran/ziran/src/commit/0fc762578e5d3e5c94d966b8144f658c8b8b6de9/tests/benchmarks/zx01/load).
Its inputs were the same bytes behind a rejection marker.

| App, warm image | Eager load, ms | Paired change, ms | Resident load, ms | Paired change, ms | Peak change, eager KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Explorer | 4.82 → 4.97 | +0.19 | 0.86 → 0.69 | −0.19 | −500 |
| Kanban | 23.02 → 23.53 | +0.90 | 11.16 → 11.07 | +0.01 | −1,652 |
| Terminal | 13.58 → 14.19 | +0.57 | 2.78 → 2.36 | −0.40 | −1,328 |
| Workbook | 7.05 → 7.14 | +0.26 | 1.03 → 0.72 | −0.34 | −676 |

Those 32 pairs ran on Linux x86-64 with a Ryzen 9 9950X, GCC 14.2 and
Python 3.13.5. They describe the patched reader, not the production runtime.
