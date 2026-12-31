# Offline stock web builds on shared Omega

Each row compares 5 pairs with fresh Ziran caches or 20 pairs with warm caches. The last fresh cache per mode carries into repeats and edits. Pair order alternates. All five output files matched byte for byte in all 90 pairs. Every edit changed the portable image. Times are wall milliseconds, shown as median / nearest-rank p95.

| Input | Case | Prepared SDK | Source engine |
|---|---|---:|---:|
| Lua console | Fresh | 117 / 149 | 25,215 / 32,616 |
| Lua console | Repeat | 65 / 146 | 235 / 356 |
| Lua console | Edit | 70 / 104 | 232 / 295 |
| TSX view | Fresh | 108 / 116 | 47,037 / 54,919 |
| TSX view | Repeat | 75 / 91 | 332 / 399 |
| TSX view | Edit | 78 / 88 | 376 / 472 |

The console was measured before the writer extraction and the view after SDK `5264d9930`. The shared checkout and CPU load varied. These timings cover compiler invocation through file output, excluding SDK preparation, hashing, browser startup and execution. OS and Emscripten caches stayed intact. Warm and edit comparisons include the source builder's own host cache.

Run from the SDK root with matching prepared packs. Run each workload separately.

```sh
export MAKEFLAGS=-j1 JOBS=1 ZIRAN_BUILD_JOBS=1 EMCC_CORES=1 BINARYEN_CORES=1
python3 -B tests/benchmarks/web-stock.py build/web-stock console
python3 -B tests/benchmarks/web-stock.py build/web-stock view
```

`web-stock-console-omega.jsonl` and `web-stock-view-omega.jsonl` include child CPU milliseconds, process and thread counts, summed RSS and private bytes, and the first output size and gzip size per case. The sampler waits up to 20 ms between observations. Short peaks may be missed and shared resident pages can be counted more than once.

## Additional workloads

`os_current_dir` and `loop_sendfile` measure ZX-to-web builds. Both modes
receive the same image, with Python parsing and image generation outside the
sample. `http` uses a browser request that needs a suspending service engine.
`avif` links the native AVIF decoder and checks its license file along with the
other five outputs. Both TypeScript workloads include frontend compilation.
Provider preparation precedes the samples. Use a writable pack directory with
current stock shells. A fresh AVIF source cache can require downloads and a
library rebuild. Keep these costs separate from warm edits in any comparison.

Add `--check` to verify each workload and an edit without collecting timings.
This uses the normal source cache and an isolated offline cache. It requires
`strace` to check that only the compiler runs and no connection is attempted
during each offline build. Timed builds run without tracing. For example,
`python3 -B tests/benchmarks/web-stock.py build/web-stock http --check`.
These checks add no timing observations to the table above.

`--check` also opens the offline `app.html` in Chromium. For Lua, Python and
AVIF it checks for the native output of the same `app-web.zx` image. The view
must show the new text and the HTTP request must return a local fixture served
by the browser harness. Set `CHROMIUM` to the browser executable if needed.
These runtime checks run after artifact comparison and outside the compiler trace.
