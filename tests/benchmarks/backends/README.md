# Native backend comparison

Run this optional experiment from the SDK root on Linux x86-64. Use a new
output directory outside the checkout. Leave `CARGO_TARGET_DIR` unset for an
isolated Cargo build or point it at an external cache to reuse dependencies.

```sh
python3 tests/benchmarks/backends/run.py --runs 12 --arm --out /tmp/zx-probe-01
```

The experiment needs the normal ZX build, Node with TypeScript support,
Python 3.10+, Clang 19, Rust and Cargo. `--arm` adds LLD 19 and qemu-aarch64.
The SDK and its applications have no new build dependencies. Keep the output
while reviewing `report.json`, the captured C, emitted IR, objects, packages
and entry counts. Each round rotates the six commands and uses new processes.
The wall clock includes startup, loading, any JIT work and exit. The output
check and separate profile runs are outside the timed region.

## What each mode does

`run.py` builds `fixture.ts` once and reopens its bytes with `inspect --graph`.
The digest must match both the packaged image and the control binder. The
lowerers receive only verified graph data. The reference executes the same
TypeScript in Node with its print import replaced and its entry invoked.
`tests/coverage/portable.ts` also runs the image in the web executor on Node.

| Mode | Code used in the packaged runner |
| --- | --- |
| `control` | Unmodified SDK package with Clang 19 at `-O1` |
| `scan-only` | Replace just the checked scan with a typed C99 function |
| `typed-c` | All five eligible bodies as C99 at `-O2 -ffp-contract=off` |
| `llvm` | The same five functions expressed directly in LLVM IR at `-O2` |
| `clif` | Five Cranelift objects with the speed optimization level |
| `jit` | Cranelift compiles the five functions in the binder on every launch |

All variants retain the generated C initializer and main function. The
candidate shared objects still contain the original C groups. The adapter
changes dispatch only after validating the SDK's digest and native layout.
The selected wrappers must each run at least once. A missing entry, output
mismatch, compilation failure or interpreted entry fails the experiment.
`object_ms` covers object generation alone. Clang includes process creation,
whereas Cranelift runs in the harness process with its library already loaded.
Compare the JIT library size separately from the loaded program object.

## Boundary and limitations

The C adapter passes fixed-width words to the private Rust library. It owns
the input records through compilation and retains the returned JIT handle
until shutdown. Steps use five `uint32_t` fields documented in `lower.py`.
Scalar calls take two doubles and return a double. Callers get a function
pointer checked against the live closure's ID, signature and capture count.
Only pure scalar targets are allowed. A module binding is reread at each
entry. A scan receives a borrowed byte pointer, length, numeric limit and
error flag. It cannot call a function or retain the pointer. Out-of-range
reads fail the probe. General JS property behavior remains in the SDK.

The prototype rejects unsupported graph shapes, including captured closures,
block arguments, allocation and exception handling. A real callback, writes
inside a borrow, host imports, suspension and cross-module lifetimes still
need separate experiments. `arm.c` checks the two object backends under
emulation using a freestanding caller. It covers argument passing, NaN,
negative zero, views, mutation and an invalid read. It does not run Android.

The [Cranelift](https://github.com/bytecodealliance/wasmtime/tree/v29.0.1/cranelift)
crates are pinned to 0.116.1 and target-lexicon to 0.13.2. Both use Apache-2.0
WITH LLVM-exception. Cargo.lock records the transitive versions and checksums.
[LLVM](https://releases.llvm.org/19.1.0/docs/LangRef.html) is supplied by the
host toolchain. No compiler binaries are checked in. Updating these tools
requires rerunning the ABI, parity, size and timing checks on both targets.

See the [measurements and decision](../../../plans/zx04/native-probe.md).
