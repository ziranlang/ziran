# Linux runner text output

From the SDK root, run `make build/ziran-run`, `./ziran build tests/benchmarks/runner-text/output.ts -o build/runner-text.zx` and `python3 tests/benchmarks/runner-text/measure.py`. The script checks the entire output once, then measures 11 launches with stdout directed to `/dev/null`. It includes startup and shutdown and excludes compilation and terminal rendering.

On Linux x86-64 the same image printed 1,024 lines of 64 KiB each. With runtime `981e559` the median was 36.05 ms. With `96e501a` it was 7.19 ms. This workload isolates sustained ASCII output. It does not measure UI rendering or general interpreter throughput.

## Forward and reverse searches

Build with `./ziran build tests/benchmarks/runner-text/search.ts -o build/runner-search.zx` and run `python3 tests/benchmarks/runner-text/search.py`. Optional runner paths after the script name select executables to compare. Each executable runs 12 times in alternating order. Every run checks the sum of match offsets and missing-pattern results in a log containing 4,096 Unicode rows. The times include process startup and shutdown.

On Linux x86-64, 12 alternating launches per installed runner gave these medians for the same image, including the shell launcher. Runner `54db4dc` took 35.48 ms and `5b94977` took 4.55 ms. The slowest new launch took 40.50 ms. This comparison measures long log searches only.
