# Uxn comparison correctness

Captured 2026-12-21T02:53:06.084896+00:00 on omega.

All 67 cases matched native C, the pinned official Uxn CLI and the independent Python oracle: 134 fresh process executions, exact stdout, empty stderr and exit zero. No SDK compiler or runtime was invoked.

| Contract | Verified cases |
| --- | ---: |
| integer | 11 |
| control | 11 |
| calls | 11 |
| strings | 11 |
| collections | 11 |
| io | 12 |

Each non-I/O contract covers rounds 0, 1, 2, 3, 7, 31, 255, 256, 257, 513 and 2000. I/O covers both 0- and 2000-round variants with empty input, NUL, `ff`, newlines, all byte values and the full 4096-byte input. Recursive Fibonacci, ASCII loads and indexed writes/reads execute in Uxntal; no expected-output shortcuts are used.

The [JSON record](zx01-comparison-uxn-validation.json) retains exact reference outputs, command vectors, build flags, input/source/artifact/tool hashes and primary tool provenance. Native C uses `cc -std=c99 -O2 -g0`. The original reports were preserved.

This is untimed correctness evidence for the recorded source snapshot. It supplies no process-time, throughput, RSS or allocation score. Uxn float and allocator contracts remain unsupported in this harness. See the [contracts and reproduction](../zx01/comparison/README.md).
