# Cache float DataView methods in the trusted Wasm adapter

Binding the float DataView methods once per allocation reduced warm export
time on all six tested programs. ZX04 ran 1.64× faster by geometric mean,
saving 39.02% of its time. cleverWASM still won every comparison. The geometric
mean of the new ZX04 to cleverWASM time ratios was 399.64×.

This change applies to the benchmark adapter. It uses existing ZX04 calls
and does not change the runtime or claim a general application speedup.
The trusted fixtures do not replace DataView methods. Both integer and float
accesses retain one backing store. Memory growth creates a new view and
rebinds every saved float method.

| Program | Control ZX04 ms | Bound calls ZX04 ms | cleverWASM ms | New time ratio |
| --- | ---: | ---: | ---: | ---: |
| `polybench/cholesky` | 27.71010 | 15.86487 | 0.039540 | 401.24× |
| `polybench/fdtd-2d` | 19.10752 | 12.17779 | 0.034760 | 350.34× |
| `polybench/ludcmp` | 26.38623 | 14.14938 | 0.036085 | 392.11× |
| `polybench/correlation` | 7.35647 | 5.16903 | 0.013795 | 374.70× |
| `polybench/lu` | 32.32443 | 19.05093 | 0.049185 | 387.33× |
| `compute/zig-sparse-cg` | 340.35266 | 215.93651 | 0.423991 | 509.30× |

## Measurement and checks

On 16 December 2026, both ZX04 variants used the same frozen compiler and
runner, with the pinned cleverWASM executable as a third control. Each program
ran in four rotated rounds on CPU 31 of the same Ryzen 9 9950X. Each process
made three warm-up calls and five timed calls. The table uses medians of all
20 timed calls. Every returned integer matched the expected value. Separate
entry profiles confirmed compiled guest bodies and zero interpreted entries.
Six additional programs passed return-value and compiled-entry checks, including
ADI, Durbin, ray tracing, terrain, Fibonacci and sieve.

The compiler and runner include concurrent development changes. The identical
binaries across both variants isolate this adapter change. Their hashes,
image hashes, source hashes, counters and individual timings are in the
[raw report](wasm-float-calls.json). This six-case selection cannot establish
performance for the full 162-workload suite.

Two small Wasm fixtures matched Node WebAssembly, the portable ZX04 executor
and packaged AOT. They cover aligned and unaligned floats, shared integer
accesses, preserved data and zeroed bytes after growth, refused growth, and
a store spanning a page boundary.

An earlier experiment exposed the existing float typed arrays to C99 and
used indexed access for aligned floats. It increased time on all six tested
programs by 11–69%. That candidate was removed before this change. Direct
indexed access requires further compiler work before it can replace these
calls profitably.
