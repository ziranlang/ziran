# ZX01 comparison verification

The [capture](zx01-measured.json) contains 3,456 samples from 54 verified
workload and runtime combinations. Each combination includes 32 startup runs
and 32 workload runs. The runs shared logical CPU 0 on a busy Linux host from
03:59:59 through 04:01:30 UTC on 21 December 2026. All samples are included.

The independent checks matched 108 artifact hashes, 217 frozen file hashes,
590 SDK source inputs and both SDK executables. All 20 ZX01 images passed
output and graph validation. Recalculating the 324 metric summaries and the
throughput summaries from the individual runs reproduced the [report](zx01-measured.md).

## Observed SDK artifacts

| Artifact | SHA-256 |
| --- | --- |
| build/ziran-compile | 3c8dcf61942703923528001847b3de2bb31e06318d73441abc04fbf086984345 |
| build/zx-core | 3cc397f56bcfdcdc124f3ebbf442349290bb980c2fc1d57b272b99333d3bcbdc |
| zx01-measured.json | 567abda4805449a9f2b55c8074fb9f011d713d6d550d229d1009cc96d2c32cd2 |
| zx01-measured.md | f9cdd2edfae98724aba035cea285e41facde28f6213c52400daf4bc36ecbecf2 |

Individual benchmark artifact hashes, build commands, runtime closures,
source fingerprints and raw observations are retained in [the capture](zx01-measured.json).
