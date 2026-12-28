# Linux runner text output

From the SDK root, run `make build/ziran-run`, `./ziran build tests/benchmarks/runner-text/output.ts -o build/runner-text.zx` and `python3 tests/benchmarks/runner-text/measure.py`. The script checks the entire output once, then measures 11 launches with stdout directed to `/dev/null`. It includes startup and shutdown and excludes compilation and terminal rendering.

On Linux x86-64 the same image printed 1,024 lines of 64 KiB each. With runtime `981e559` the median was 36.05 ms. With `96e501a` it was 7.19 ms. This workload isolates sustained ASCII output. It does not measure UI rendering or general interpreter throughput.

## Forward and reverse searches

Build with `./ziran build tests/benchmarks/runner-text/search.ts -o build/runner-search.zx` and run `python3 tests/benchmarks/runner-text/search.py`. Optional runner paths after the script name select executables to compare. Each executable runs 12 times in alternating order. Every run checks the sum of match offsets and missing-pattern results in a log containing 4,096 Unicode rows. The times include process startup and shutdown.

On Linux x86-64, 12 alternating launches per installed runner gave these medians for the same image, including the shell launcher. Runner `54db4dc` took 35.48 ms and `5b94977` took 4.55 ms. The slowest new launch took 40.50 ms. This comparison measures long log searches only.

With AVX-512BW available and the native launcher installed, the same comparison gave 34.72 ms for `54db4dc` and 2.05 ms for `bb955a2` (16.9×). A separate run comparing `54db4dc` against `~/.local/bin/zx` gave 33.19 ms and 1.92 ms. Both runs used the unchanged `runner-search.zx` (SHA-256 `96915a9cf319bdbacc5c9f56856c132a0d0607ff88b2bc9588b46adf6026861e`), with 12 launches per executable per run. These timings include both the search and launcher changes.
