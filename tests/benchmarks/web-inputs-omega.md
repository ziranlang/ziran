# Web engine inputs on Omega

On 30 December 2026, `a44b84e08` used the compiler’s verified ZX graph to select engine parts. The corresponding baseline used the SDK reader and JavaScript graph. Omega was shared with other work. The two series ran sequentially, so wall time includes unrelated contention. The benchmark forces engine builds and uses a new private Ziran cache per series. It leaves system and Emscripten caches intact. Two programs alternate in the same series. The second program may reuse common inputs.

```sh
EMCC_CORES=2 BINARYEN_CORES=2 python3 -B tests/benchmarks/web-build.py --memory --rounds 21 tests/coverage/python/programs/loop_sendfile.py tests/coverage/python/programs/os_current_dir.py
```

`web-inputs-omega.jsonl` contains all 42 observations. The sampler adds resident memory for the process tree every 50 ms. Shared pages can count more than once, and short peaks can be missed. Each repeat column shows the median and nearest-rank p95 of 20 builds.

| Program | First wall s | First peak MiB | Repeat wall s | Repeat CPU s | Repeat peak MiB |
|---|---:|---:|---:|---:|---:|
| loop_sendfile.py | 18.366 | 631.3 | 1.530 / 1.667 | 1.638 / 1.719 | 424.4 / 433.4 |
| os_current_dir.py | 14.956 | 532.8 | 0.706 / 0.794 | 0.803 / 0.900 | 325.1 / 339.0 |

## Initial comparison

The same command with `--rounds 3` ran before and after the change. Each cell lists the first build and two repeats. The earlier checkout had SDK `0eee0d9c0` and compiler `8bf2b562`. Both series and the longer run produced the same output digests for each program. The short comparison shows reduced memory for both. It does not establish a general speedup.

| Program | Graph reader | Wall s | CPU s | Peak MiB |
|---|---|---|---|---|
| loop_sendfile.py | SDK | 22.481, 5.214, 1.512 | 22.099, 1.783, 1.786 | 755.7, 566.8, 562.8 |
| loop_sendfile.py | Compiler | 17.765, 1.924, 1.617 | 20.127, 1.851, 1.728 | 617.6, 442.8, 436.5 |
| os_current_dir.py | SDK | 16.303, 0.766, 0.905 | 19.461, 0.957, 0.937 | 584.5, 396.6, 386.7 |
| os_current_dir.py | Compiler | 17.688, 0.956, 0.932 | 21.334, 1.003, 1.038 | 531.6, 344.1, 330.8 |

Each first build still ran three emcc compile batches, a relocatable link and two final links. Each repeat queried emcc for its version. No repeat sampled a running wasm-opt process. The result covers these two applications with the engine built from source. It excludes browser start time and the cost of other engine configurations.
