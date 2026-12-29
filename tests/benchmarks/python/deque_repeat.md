# Bounded deque repetition

Run `python3 -B tests/benchmarks/python/measure_queue.py deque_repeat` from the SDK root.
The benchmark removes the first two of nine integers, then repeats the seven
remaining values with a limit of 19. Each process checks 24 consecutive repeat
counts starting at the number shown. The retained sequence begins with a
partial copy and ends with two full copies.

The same ZX image runs both algorithms. The `deque` case uses `history * count`.
The `list` control explicitly builds all copies, takes the last 19 values and
constructs a deque. Both print the mode, first count, unchanged source values
and checksum of 2400. The harness checks every result against isolated CPython
3.13.5, reverses the run order each round and discards one warmup per case.
Times are fresh-process wall milliseconds including startup, excluding compilation.

| Runtime | Algorithm | First count | Median | Seven samples |
| --- | --- | ---: | ---: | --- |
| CPython | deque | 16384 | 8.999 | 8.999, 8.464, 10.007, 8.922, 10.591, 10.331, 8.890 |
| ZX | deque | 16384 | 20.736 | 19.144, 19.983, 20.921, 20.777, 20.736, 24.233, 20.027 |
| CPython | list | 16384 | 10.970 | 10.970, 10.632, 11.073, 10.715, 9.910, 11.549, 11.025 |
| ZX | list | 16384 | 94.878 | 94.878, 90.183, 99.790, 97.901, 93.820, 90.932, 95.136 |
| CPython | deque | 65536 | 10.875 | 10.875, 8.263, 8.272, 12.187, 12.628, 10.022, 11.246 |
| ZX | deque | 65536 | 24.197 | 25.076, 21.720, 24.197, 23.959, 25.753, 21.817, 25.057 |
| CPython | list | 65536 | 16.103 | 16.103, 13.312, 13.615, 22.589, 16.734, 15.274, 16.244 |
| ZX | list | 65536 | 312.279 | 312.279, 277.100, 299.724, 319.154, 303.865, 334.193, 349.202 |

The ZX list control took 4.58× and 12.91× as long as bounded repetition.
These ratios compare algorithms in one build. At the larger size ZX deque
repetition took 2.23× as long as the equivalent CPython operation.

## SHA-256 evidence

- `deque_repeat.py` — `9aeef64fed8428f8397651ffe6441b2e637300f1d0ad5d8ecab19992aff53ea9`
- `collections_module.h` at `0e7b3a5` — `5e6fb6f1db9c04b00cc0b47857fff01d5f0aa840467200c65b08a05892242a81`
- `ziran-run` — `476ae1e446eada5e837f4d44648f0ff7ddd6c564a8ce85841a5940d6373f9f99`
- Common image — `8269c6f1c63c7078be3834fd5caa591b9ad5670662746c92cee476e199fe2354`

## Earlier measurements during development

The first workload used only `history * count` at 16,384 through 16,407.
The ZX median fell from 182.037 to 20.132 ms. The runner changed between
measurements and CPython also sped up. These timings cannot isolate the
compiler change or establish a 10× improvement over the previous release.

| Revision | Runtime | Median | Seven samples |
| --- | --- | ---: | --- |
| Before | CPython | 20.423 | 20.423, 24.192, 21.427, 17.001, 27.292, 19.074, 20.146 |
| Before | ZX | 182.037 | 138.113, 195.213, 161.714, 184.984, 182.037, 148.470, 214.333 |
| After | CPython | 9.680 | 10.755, 11.792, 9.680, 8.240, 8.380, 8.316, 9.774 |
| After | ZX | 20.132 | 21.359, 20.805, 20.132, 20.175, 18.238, 19.650, 19.345 |

- Initial input — `85bd3306efd9febb0db03823ea5d965f52198d7ccbfe3d68504d10e053604ba5`
- Initial `collections_module.h` — `54cc4222ddd2a9119f7a3a74411a2f2347d0855f7f64a49b8a87b33ea0b92ab7`
- Initial runner — `1109ade899d3a28a0bdbe4c93455224160e3274b49cc171e4f3304517a3a4db4`
- Initial image — `3813b6ae7f5b7b09321105ec7e5b371a9c94aa6086808c03aa7288d2644fc60d`
- Updated image — `65f19f688221f47f5552ae236d619ccff359a30164f75ae2c0de3a247ede9d37`
