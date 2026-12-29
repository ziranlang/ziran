# Python SimpleQueue backlog

Run `python3 -B tests/benchmarks/python/measure_queue.py` from the SDK root.
The workload enqueues 131,072 integers, takes half, replaces that half with
new integers, then drains the queue. It checks each removal in order. Each
process printed `131072` followed by `True 0 19327254528` on the next line
with no stderr. CPython 3.13.5 supplied the independent reference output.

The harness compiles once per series, warms up each runtime once and times
seven fresh processes per runtime, alternating which runs first. Times include
startup and exclude compilation. All samples are wall time in milliseconds.

| Queue implementation | Runtime | Samples | Median |
| --- | --- | --- | ---: |
| Shift the array | CPython reference | 22.164, 20.752, 431.642, 22.634, 24.214, 32.412, 21.925 | 22.634 |
| Shift the array | ZX | 2893.955, 2973.188, 3417.024, 2992.317, 3086.107, 2808.916, 2853.846 | 2973.188 |
| Advance a cursor and compact periodically | CPython reference | 21.905, 21.808, 50.423, 26.372, 29.033, 20.775, 37.511 | 26.372 |
| Advance a cursor and compact periodically | ZX | 561.591, 560.242, 634.511, 566.146, 569.594, 559.458, 583.726 | 566.146 |

ZX ran this workload 5.25× faster after the queue changes. Its median was
still 21.47× the CPython median in the second series. The workload and runner
hashes matched across series. Other SDK sources were changing on this shared
machine, so these numbers apply to the measured images only.

## SHA-256 evidence

- `queue_fifo.py` — `749b4315cb545cd147364a37eb6342b1b81aad9bb4a48787339c8da7aa18c531`
- `ziran-run` — `1109ade899d3a28a0bdbe4c93455224160e3274b49cc171e4f3304517a3a4db4`
- `queue.c` at `a2ac821` — `0448973ae55581347ba230797f95ca8e1464427b8f374b47e77ba2aacdb453c8`
- Before image — `cea2f25468f303d53acd1505137ba08eb68bea818eacfb29a70f1b61371cbfa7`
- `queue.c` at `0520bc6` — `0405e44c4eef7a08fe4a1125e5261b8ee555b1516c3a0ddb58d04684edf2daa3`
- After image — `0f9cecdb86857203bbdd96a126894374e4ccc70cbdb4a45abed7a407f5065683`
