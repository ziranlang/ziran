# Native backend comparison

This optional benchmark compares narrow code generators using one verified
ZX01 image. The SDK's [native backend](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/llvm.md) emits
LLVM IR directly; the benchmark does not restore an earlier image reader or
production backend. SDK defaults remain separate from these measurements.

## Run

Run from the SDK root on Linux x86-64, using a fresh output directory outside
the checkout. The harness requires Clang 19, Rust/Cargo, Node with TypeScript
support and Python 3.10+. `--arm` additionally requires LLD 19 and
`qemu-aarch64`; `--originals` requires the Wasm linker from LLD 19.

```sh
python3 tests/benchmarks/backends/run.py --runs 12 --arm --originals --out /tmp/zx-probe-01
python3 tests/benchmarks/backends/run.py --runs 12 --arm --effects --out /tmp/zx-effects-01
```

These are separate numeric and effects runs. `--effects` and `--originals`
cannot be combined. Cargo dependencies are pinned by `clif/Cargo.lock`;
`CARGO_TARGET_DIR` can select an external cache. Keep the output directory
when reviewing a result. No comparison binaries are SDK dependencies.

## Current compilation path

The harness builds the source fixture, inspects the reopened typed graph,
and checks the saved image digest. The control is the complete SDK package.
For each distinct set of replacement kernels, the harness uses the SDK's
native selection profile to emit only the remaining bodies. It verifies the
image digest and empty replacement slots before linking each driver. This
prevents direct LLVM calls from bypassing the probe wrappers. Selection files
are generated masks, not measured counts. Each mode records its driver hash
and replaced IDs separately from the observed execution and wrapper counts.

| Mode        | Selected bodies                                           |
| ----------- | --------------------------------------------------------- |
| `control`   | Ordinary SDK LLVM package                                 |
| `scan-only` | Checked numeric byte scan emitted as C99                  |
| `typed-c`   | Eligible numeric bodies emitted as C99                    |
| `llvm`      | Eligible bodies emitted directly as LLVM IR               |
| `clif`      | Eligible bodies emitted as Cranelift objects              |
| `jit`       | Cranelift compiles eligible bodies at process load        |
| `adaptive`  | Effects visitor promotes after its initial portable calls |

The numeric run uses `scan-only`; the effects run uses `adaptive` instead.
These are deliberately narrow benchmark adapters. Eligibility is checked
against graph structure, types, captures and effects. A binding validates
the exact image and native layout before installing an entry.

## Correctness and timing

Every participant must match the Node reference. The same image is also
checked in the portable native runner and independent web executor. Separate
profiles require actual entries to every selected wrapper and report app and
module bodies independently of host code. Missing entries, output mismatches
and unexpected interpreted entries fail the run.

Each timing round rotates participant order and launches fresh processes.
Elapsed time includes loading, compilation at load, execution and shutdown.
Object generation, package construction, compiler-library size and warm
source controls are reported separately. `--originals` checks native C and
original Wasm results before comparing their process and warm-call samples.
Those source controls allow whole-program optimization across calls.

The effects fixture uses the real Bytes module and checks allocation,
callback replacement, mutation, recursive entry, exceptions and forced
collection. Its adaptive wrapper can invoke the portable body, so read the
separate `tier.cold`, `tier.misses` and `tier.promoted` counts rather than
inferring native execution from the wrapper's runtime profile. Retirement
checks cover recursive calls, unwinding and shutdown. Their synchronous
visitor protocol does not establish asynchronous retirement safety.

`--arm` checks the LLVM and Cranelift object ABIs under QEMU. It does not
establish physical ARM64 or Android execution, input latency or memory use.
Keep full-app acceptance separate: see the [ZX01 performance
criteria](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/acceptance.md) and the [current measurement
index](../../../plans/zx01/suites/run-status.json).
