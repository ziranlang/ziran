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

## Direct generator steps

Before this change, 1,024 round trips made 1,030 calls to the Python awaitable
adapter. Even a send that yielded immediately started a task. The second
consumer, `async_stream.py`, also entered the generator request handler 1,026
times and installed a loop exception handler for each item and the final read.

Compiler `328ad3a` lets the consumer read a Python generator's private step
when it recognizes the original method. A yielded awaitable stays a value.
An actual wait inside the generator still suspends the caller. `async for`
checks the end flag on normal exhaustion. An unexpected `StopAsyncIteration`
inside the generator still raises `RuntimeError`. Stored requests, `athrow`,
custom methods and tracked coroutines retain their existing await protocol.

### Paired medians in milliseconds

Each size alternated CPython 3.13.5, the saved image from the preceding
milestone and the new image with the reverse order. The same ZX runner ran
both images. Every process matched isolated CPython stdout with empty stderr.
The medians use seven rounds after one warmup.

| Consumer | Items | CPython | Previous ZX | New ZX | ZX time reduction | New ZX / CPython |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Send and throw | 1,024 | 36.710 | 13.573 | 12.830 | 5.5% | 0.35× |
| Send and throw | 16,384 | 38.346 | 60.190 | 52.677 | 12.5% | 1.37× |
| Async for | 1,024 | 38.425 | 11.740 | 9.961 | 15.2% | 0.26× |
| Async for | 16,384 | 33.939 | 64.418 | 40.551 | 37.1% | 1.19× |

The standard two-runtime harness independently rebuilt the same images.
For send and throw, ZX and CPython medians were 11.134 and 35.267 ms at
1,024 items, then 54.256 and 35.525 ms at 16,384. For `async_stream` they
were 9.892 and 34.889 ms, then 42.360 and 36.701 ms. Scheduling varied
between runs. Both large workloads still took longer on ZX.

Separate module profiles at 1,024 items counted 36 awaitable adapter calls
for each consumer. The stream entered the request handler once to acquire
its iterator. Both consumers still pay for generator state transitions,
the generator's own exception handler and Python arithmetic on each item.
The 16,384-item execution profiles recorded only interpreted entries.

| Consumer | Interpreted entries before | After | Objects allocated before | After |
| --- | ---: | ---: | ---: | ---: |
| Send and throw | 266,040 | 234,804 | 209,439 | 192,532 |
| Async for | 305,179 | 174,097 | 351,360 | 171,092 |

<details>
<summary>Paired samples and image identifiers</summary>

| Consumer | Items | Runtime | Seven samples (ms) |
| --- | ---: | --- | --- |
| Send and throw | 1,024 | CPython | 32.885, 32.502, 32.507, 36.710, 41.469, 38.438, 62.541 |
| Send and throw | 1,024 | Previous ZX | 11.044, 10.906, 11.180, 14.540, 15.058, 13.573, 13.968 |
| Send and throw | 1,024 | New ZX | 11.842, 11.650, 11.196, 14.056, 16.564, 14.407, 12.830 |
| Send and throw | 16,384 | CPython | 38.346, 42.052, 34.957, 37.743, 34.187, 46.076, 44.920 |
| Send and throw | 16,384 | Previous ZX | 63.237, 62.260, 90.984, 60.190, 57.025, 58.924, 57.572 |
| Send and throw | 16,384 | New ZX | 63.501, 50.959, 52.745, 49.762, 52.677, 54.513, 50.593 |
| Async for | 1,024 | CPython | 36.698, 38.425, 33.089, 35.692, 46.431, 42.777, 42.613 |
| Async for | 1,024 | Previous ZX | 11.740, 13.241, 11.486, 12.927, 11.535, 15.565, 11.607 |
| Async for | 1,024 | New ZX | 9.961, 9.304, 9.820, 9.696, 10.403, 10.788, 10.363 |
| Async for | 16,384 | CPython | 36.592, 35.488, 33.450, 32.643, 32.805, 33.939, 40.548 |
| Async for | 16,384 | Previous ZX | 65.335, 68.219, 64.227, 62.424, 61.850, 66.642, 64.418 |
| Async for | 16,384 | New ZX | 40.454, 40.551, 41.055, 39.556, 38.667, 42.309, 41.377 |

Runner SHA-256 was `1e358e76116b5ec9428cfc5beb3e4536f4781e7ea16e354d80f417ab63ef6d28`.

| Consumer | Previous image SHA-256 | New image SHA-256 |
| --- | --- | --- |
| Send and throw | `e7e640d45adb534f5e9736e87a81cfc19e4580c34a9c4fe357b054fbbac4d6ff` | `5f12db440cb9749d635701987b40fa02313c567d45d32d4a3fd7b38003a2731d` |
| Async for | `c338e586708f3e81278fd81545d2e7f7108ac4212dee27be14834fe258210a43` | `896249788b1f0eec6c445659d60c9cb60f024acb70f10f1011f3bffae3d39070` |

</details>

## One task per request

The initial profile counted 16,386 entries into each of two resume functions
and 32,776 calls to the Python awaitable adapter. The private iterator ran in
its own task and the Python wrapper protected each step a second time.
Compiler `4a96deb` runs the iterator in the request task. Its existing handler
reports an uncaught error to the wrapper after generator cleanup. Generated
switches also test suspension points before internal jump targets.

A second consumer, `async_stream.py`, drains a generator with `async for`. It
pauses every 64 items and awaits cleanup on exhaustion. Run it with
`python3 -B tests/benchmarks/python/measure_queue.py async_stream`. The expected
sums and delivery counts are `523776 [1024]` and `134209536 [16384]`.

### Paired replay

The runner changed during development. The comparison below used one runner
for both saved images. For each size, one warmup and seven measured rounds
alternated CPython 3.13.5, the previous ZX image and the new image with the
reverse order. Each fresh process had to match the isolated CPython output
and produce no stderr. Times are wall-clock medians in milliseconds.

| Consumer | Items | CPython | Previous ZX | New ZX | ZX time reduction | New ZX / CPython |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Send and throw | 1,024 | 38.335 | 13.948 | 12.003 | 13.9% | 0.31× |
| Send and throw | 16,384 | 43.040 | 81.453 | 66.446 | 18.4% | 1.54× |
| Async for | 1,024 | 41.629 | 14.816 | 13.312 | 10.2% | 0.32× |
| Async for | 16,384 | 38.264 | 86.572 | 72.903 | 15.8% | 1.91× |

The standard two-runtime harness separately measured ZX and CPython at
12.978 and 36.000 ms for 1,024 round trips, then 66.714 and 40.908 ms for
16,384 (1.63×). For the stream it measured 14.089 and 38.675 ms at 1,024,
then 70.065 and 42.750 ms at 16,384 (1.64×). Host load varied across runs.

<details>
<summary>Paired samples and image identifiers</summary>

| Consumer | Items | Runtime | Seven samples (ms) |
| --- | ---: | --- | --- |
| Send and throw | 1,024 | CPython | 40.642, 36.480, 37.565, 38.335, 43.154, 39.241, 38.024 |
| Send and throw | 1,024 | Previous ZX | 14.300, 13.402, 14.042, 13.693, 17.606, 13.323, 13.948 |
| Send and throw | 1,024 | New ZX | 13.632, 12.003, 11.726, 12.173, 12.593, 11.235, 11.308 |
| Send and throw | 16,384 | CPython | 37.971, 40.572, 42.520, 43.040, 80.602, 48.985, 46.413 |
| Send and throw | 16,384 | Previous ZX | 81.453, 79.639, 77.979, 77.164, 117.181, 87.288, 110.692 |
| Send and throw | 16,384 | New ZX | 64.844, 61.958, 69.166, 66.318, 66.446, 90.008, 84.236 |
| Async for | 1,024 | CPython | 38.501, 46.126, 44.521, 45.455, 41.629, 39.861, 37.449 |
| Async for | 1,024 | Previous ZX | 14.046, 18.954, 14.816, 14.743, 15.828, 16.441, 14.519 |
| Async for | 1,024 | New ZX | 12.904, 13.980, 14.165, 14.805, 12.739, 12.804, 13.312 |
| Async for | 16,384 | CPython | 38.264, 34.646, 38.957, 38.062, 43.307, 41.915, 36.758 |
| Async for | 16,384 | Previous ZX | 95.762, 95.615, 84.466, 84.063, 108.560, 86.572, 85.154 |
| Async for | 16,384 | New ZX | 95.141, 65.145, 65.808, 75.782, 73.693, 72.250, 72.903 |

Runner SHA-256 was `5a51557e06fcd44e60491c511dc948314ac064d22700669b1021d4cba47c50aa`.

| Consumer | Previous image SHA-256 | New image SHA-256 |
| --- | --- | --- |
| Send and throw | `ec499213376310248620cf2f4b573ae7020dc25bc409ba6b3d2846e50c977f59` | `e7e640d45adb534f5e9736e87a81cfc19e4580c34a9c4fe357b054fbbac4d6ff` |
| Async for | `eed84db71b08b61755b09479f202fcf87bfb5b9edf7ed4f4e451e417324edb90` | `c338e586708f3e81278fd81545d2e7f7108ac4212dee27be14834fe258210a43` |

</details>

Separate execution and heap profiles on that runner showed no native function
entries. For send and throw, calls to the awaitable adapter fell to 16,390.

| 16,384 items | Send and throw, previous | Send and throw, new | Async for, previous | Async for, new |
| --- | ---: | ---: | ---: | ---: |
| Interpreted entries | 331,585 | 266,040 | 370,719 | 305,179 |
| Allocated objects | 340,629 | 209,439 | 482,473 | 351,360 |
| Accounted bytes | 44,069,312 | 29,612,632 | 63,208,352 | 48,718,624 |
| Collections | 16 | 11 | 23 | 18 |

## Immediately awaited requests

Compiler `e0a56a6` and Python module `222fc92` produced the same checksums and
cleanup lists as CPython 3.13.5. An immediate `await` of the original `asend`,
`__anext__` or `aclose` on a Python async generator can call its resume function
directly. Requests stored for later use still have independent, single-use
state. The generator also reuses its private iterator methods and clears its
running flag on both exits from a single protected call.

| Round trips | Runtime | Median (ms) | Seven samples (ms) |
| ---: | --- | ---: | --- |
| 1,024 | CPython | 41.635 | 41.635, 43.473, 64.568, 67.533, 38.128, 38.318, 38.107 |
| 1,024 | ZX | 14.515 | 13.550, 14.386, 14.976, 17.373, 14.016, 15.740, 14.515 |
| 16,384 | CPython | 41.251 | 40.955, 38.133, 49.327, 93.283, 41.251, 38.558, 49.103 |
| 16,384 | ZX | 80.972 | 79.011, 79.679, 92.134, 123.733, 78.767, 88.472, 80.972 |

At 16,384 round trips ZX took 1.96 times as long as CPython. The samples include
host scheduling delays. To compare the two ZX images on the same runner, a
separate replay interleaved CPython, the previous image from the direct generator
transitions section and the new image. It alternated order and checked every
output, with one warmup and seven timed rounds per size.

| Round trips | CPython (ms) | Previous ZX (ms) | New ZX (ms) | ZX time reduction |
| ---: | ---: | ---: | ---: | ---: |
| 1,024 | 41.265 | 17.435 | 15.152 | 13.1% |
| 16,384 | 39.071 | 111.024 | 76.398 | 31.2% |

The initial profile showed one request construction per resume. Replaying with
`ZIRAN_EXECUTION_PROFILE` and `ZIRAN_HEAP_PROFILE` outside the timed runs left
only the 512 `athrow` requests. Both images ran entirely in the interpreter.

| 16,384 round trips | Previous ZX | New ZX |
| --- | ---: | ---: |
| Calls to `generator_request` | 16,386 | 512 |
| All interpreted entries | 522,585 | 331,585 |
| Allocated objects | 549,220 | 340,630 |
| Accounted bytes | 70,256,344 | 44,072,176 |
| Collections | 26 | 16 |
| Peak object count | 28,033 | 27,833 |

The new image SHA-256 was `ec499213376310248620cf2f4b573ae7020dc25bc409ba6b3d2846e50c977f59`.
The runner SHA-256 was `03f9e871866b2ddf441120bbfb4da4a3e7ca632a9b1289d5f8bedc7f920f49bf`.

## Direct generator transitions

The compiler now jumps directly between known states inside one protected call.
Python rejects concurrent requests before entering the iterator, so the private
iterator no longer needs a second queue. Each single-use awaitable holds its own
operation and input until awaited.

The same harness on CPython 3.13.5, compiler `6ad0976` and Python module `222fc92`
produced `1508644 [2943]` and `385898428 [47098]` on every run.

| Round trips | Runtime | Median (ms) | Seven samples (ms) |
| ---: | --- | ---: | --- |
| 1,024 | CPython | 33.511 | 32.880, 33.294, 33.976, 33.379, 34.638, 33.511, 37.236 |
| 1,024 | ZX | 15.914 | 15.260, 15.914, 15.237, 17.039, 15.155, 16.552, 17.215 |
| 16,384 | CPython | 36.182 | 38.279, 34.001, 35.618, 37.039, 33.251, 36.182, 36.644 |
| 16,384 | ZX | 107.212 | 105.894, 109.154, 107.212, 110.701, 105.757, 105.643, 112.484 |

At the larger size ZX still took 2.96 times as long as CPython. The new image
SHA-256 was `78fadf6846bc72d81c082097e02dfff7d46a92d9c8273c4478b47d2db6823052`.
The runner SHA-256 was `0144a880a0b5f188563b80a9783f1aaa0f5dd0ce78d140a3484e5533168f7d72`.

The runner changed between the original and current measurements. To isolate
image changes, a separate replay interleaved CPython, the original image, the
compiler change alone and both changes on that same new runner. Each size used
one warmup and seven measured rounds, alternating forward and reverse order and
checking output against CPython. At 16,384 round trips the combined changes
reduced median wall time by 42.6% compared with the original image.

| Round trips | CPython (ms) | Original ZX (ms) | Compiler only (ms) | Both changes (ms) |
| ---: | ---: | ---: | ---: | ---: |
| 1,024 | 36.745 | 20.951 | 17.039 | 15.606 |
| 16,384 | 34.887 | 184.899 | 112.016 | 106.122 |

Before editing, the execution profile identified 146,450 entries into the
counter's protected dispatch body for 16,386 resumes. Replaying both images
with `ZIRAN_EXECUTION_PROFILE` and `ZIRAN_HEAP_PROFILE` separately from timing
confirmed the reduction. Both images ran entirely in the interpreter. The
profile runner SHA-256 was `97031aca51175077ed96e8f3a86674c7a65b979751046614af02497da0837530`.

| 16,384 round trips | Original ZX | Both changes |
| --- | ---: | ---: |
| Protected dispatch entries | 146,450 | 16,901 |
| All interpreted entries | 717,678 | 522,585 |
| Allocated objects | 1,117,877 | 549,219 |
| Collections | 71 | 26 |
| Peak object count | 21,956 | 28,033 |

The peak object count increased even though cumulative allocations fell.

## Original measurement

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
