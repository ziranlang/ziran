# What does a smaller image cost to load?

The experiment reads the [short header](../packed/README.md) and the
[arithmetic distances](../README.md#can-more-additions-fit-in-four-bytes)
in an isolated build of the Linux reader. For `add.i32 v0 v1`, the current
12 bytes become `0c 82 01 00` at the start of the function. The last two
bytes mean one position back and zero positions back. The operation still
adds two 32-bit integers. There is no second format in the production loader.

[Results](results.json) cover 32 pairs in each of 50 groups. Each entry is
`[current median, experimental median, median paired change, lower, upper]`.
The bounds are pointwise 95% sign-test intervals on the paired change. A positive
time change means slower. The paired median can differ from the difference
of the two medians. Timings in the file are nanoseconds. Memory is KiB.

| App, warm image | Eager load, ms | Paired change, ms | Resident load, ms | Paired change, ms | Peak change, eager KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Explorer | 4.82 → 4.97 | +0.19 | 0.86 → 0.69 | −0.19 | −500 |
| Kanban | 23.02 → 23.53 | +0.90 | 11.16 → 11.07 | +0.01 | −1,652 |
| Terminal | 13.58 → 14.19 | +0.57 | 2.78 → 2.36 | −0.40 | −1,328 |
| Workbook | 7.05 → 7.14 | +0.26 | 1.03 → 0.72 | −0.34 | −676 |

Fully decoding these warm images took about 4% longer in paired measurements.
The interval for Explorer includes zero. With resident images, functions can
be located by length and decoded when called. Warm resident load improved in
three cases. Kanban's interval crosses zero. The length prefix and packing
changed together, so this does not isolate the contribution of either change.

All twelve images loaded in both modes. The four large apps and three small
saved files were load tests only. Four synchronous workloads produced their
expected output. The counter launched and handled a click on private Xvfb.
Both cold and warm intervals for launch and click include zero. The four app
load times cannot establish how quickly those apps become interactive. These
measurements do not cover Android, web, other CPUs or every valid instruction.

## How to reproduce

Use the dependencies and the `prepare` step from the [Linux execution
study](../execution.md#reproduce-on-linux). It supplies the pinned compiler,
source revisions and five input images. The following commands start at the
SDK root. Choose an unused output directory outside the checkout.

```sh
base=tests/benchmarks/zx01
work="$HOME/Recovery/zx01-execution"
trial="$HOME/Recovery/zx01-load"
cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -I"$base/packed" \
  "$base/load/verify-decode.c" "$base/packed/packed.c" -o "$work/verify-decode"
"$work/verify-decode"
python3 -B "$base/load/prepare.py" "$work" "$trial"
python3 -B "$base/load/run.py" check "$trial"
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 python3 -B "$base/load/run.py" run "$trial" 32
```

`prepare.py` builds two hosts from the same archived revisions. The reader
patch is applied only to the experimental export. It limits each function to
its recorded length, checks zero padding and reverses the arithmetic transform
before the existing type and control-flow checks. The two hosts accept mutually
exclusive feature words. The experiment uses `0xffffffff` as a rejection marker
and only writes `.bin` files. The original reader rejects that marker. It is
excluded from the earlier storage study's gzip measurements.

`verify-decode.c` compares the direct short operand path against the general
C99 decoder on every 16-bit header, five payload patterns, all prefix lengths
through 12 bytes, and three restricted output capacities. It compares status,
consumed bytes, operation, type, count and decoded arguments. The shared codec
has separate [boundary and malformed-input tests](../packed/README.md).

`check` verifies both sets of hashes, runs four output comparisons in each
mode and checks both cross-format rejections. `run` alternates order and
cache state, pins the process to one allowed CPU and launches a fresh process
for each sample. Only the input file's pages are conditioned and verified by
`mincore`. The host binaries and shared libraries can stay warm. Load runs
from opening the file to the return of the selected loading API. Resident mode
retains the mapping. Peak process memory is Linux `VmHWM` before disposal.
The synchronous `total` excludes process creation. Counter `ready` includes
process creation and ends at the expected label pixels. `click` ends when the
new label matches. The private X server has no input method and this test uses
only pointer input. Timings include all trials, with no outlier filtering.

Raw paired samples go to `rows-32.jsonl` and the report to `medians-32.json`.
The recorded run used Linux x86-64, Ryzen 9 9950X, GCC 14.2 and Python 3.13.5.
The core probe used the pinned Makefile's `-Os` flags on both sides. Sign-test
intervals assume independent pairs and have no adjustment for comparing many
groups. See the [separate compiler experiment](../execution.md) for changes
that already emit standard ZX01 images.
