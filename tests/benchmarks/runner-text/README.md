# Linux runner text output

From the SDK root, run `make build/ziran-run`, `./ziran build tests/benchmarks/runner-text/output.ts -o build/runner-text.zx` and `python3 tests/benchmarks/runner-text/measure.py`. The script checks the entire output once, then measures 11 launches with stdout directed to `/dev/null`. It includes startup and shutdown and excludes compilation and terminal rendering.

On Linux x86-64 the same image printed 1,024 lines of 64 KiB each. With runtime `981e559` the median was 36.05 ms. With `96e501a` it was 7.19 ms. This workload isolates sustained ASCII output. It does not measure UI rendering or general interpreter throughput.
