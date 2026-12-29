# Async generator control

Run `python3 -B tests/benchmarks/python/measure_queue.py async_generator` from the SDK root.
The program primes one counter with `asend(None)`. Each group of 32 round trips
sends 31 integers and injects one `KeyError` with `athrow`. The counter handles
that exception and continues. `aclose` runs a `finally` block that awaits one
loop turn and records the final total. The harness compares the sum of all
yielded values and the cleanup list with isolated CPython 3.13.5 on every run.

Both sizes use the same saved ZX image. Times below are fresh-process wall
milliseconds, including startup and excluding compilation. The harness reverses
run order each round and discards one warmup per runtime and size.

| Round trips | Runtime | Median (ms) | Seven samples (ms) |
| ---: | --- | ---: | --- |
| 1,024 | CPython | 37.957 | 37.760, 47.546, 41.392, 36.711, 37.028, 37.957, 44.864 |
| 1,024 | ZX | 22.597 | 22.395, 23.598, 23.411, 22.799, 22.409, 21.438, 22.597 |
| 16,384 | CPython | 39.716 | 44.026, 39.085, 40.667, 38.751, 37.313, 42.212, 39.716 |
| 16,384 | ZX | 200.635 | 200.834, 200.635, 195.923, 207.775, 196.183, 194.351, 201.029 |

Both runtimes printed `1508644 [2943]` and `385898428 [47098]` respectively.
ZX finished the smaller workload sooner. At 16,384 round trips its median was
5.05 times CPython's. Startup is included, so these measurements do not isolate
the cost of a single send or throw.

The run used Python module `395f924` and compiler `740be06`. The ZX image SHA-256
was `12ba96abb9521095ca04d950a894dc0d35fbe85e6d8db50151970485ea0fa223` and
the runner SHA-256 was `33c927ee0d7bf7874bfce38cbe29ecc802c7d8b917817ce41f68b51eddc2b19f`.
