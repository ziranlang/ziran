# Native backend comparison

This historical experiment captured generated C files. The current
[native backend](../../../docs/architecture.md#native-compilation) emits LLVM IR
directly, so the capture commands below apply only to the original experiment.

## Original setup

Run from the SDK root on Linux x86-64. Use a new
output directory outside the checkout. Leave `CARGO_TARGET_DIR` unset for an
isolated Cargo build or point it at an external cache to reuse dependencies.

```sh
python3 tests/benchmarks/backends/run.py --runs 12 --arm --originals --out /tmp/zx-probe-01
python3 tests/benchmarks/backends/run.py --runs 12 --arm --effects --out /tmp/zx-effects-01
```

The experiment needs the normal ZX build, Node with TypeScript support,
Python 3.10+, Clang 19, Rust and Cargo. `--arm` adds LLD 19 and qemu-aarch64.
`--originals` needs the Wasm linker from LLD 19.
The SDK and its applications have no new build dependencies. Keep the output
while reviewing `report.json`, the captured C, emitted IR, objects, packages
and entry counts. Each round rotates the six commands and uses new processes.
The wall clock includes startup, loading, any JIT work and exit. The output
check and separate profile runs are outside the timed region.

## Numeric fixture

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
mismatch, compilation failure or unexpected interpreted entry fails the experiment.
`object_ms` covers object generation alone. Clang includes process creation,
whereas Cranelift runs in the harness process with its library already loaded.
Compare the JIT library size separately from the loaded program object.

`--originals` additionally compiles `original.c` directly as a native executable
and freestanding Wasm using the same Clang optimization flags. Node loads the
Wasm directly. Both controls take their loop counts at run time. Time the
processes in alternating order separately from the ZX experiments. Check all
seven outputs for each cold launch, five warmups and each measured warm call.
Warm samples exclude process startup, compilation and output. The source
controls permit whole-program C optimization across calls.

## Allocation, exceptions and adaptive dispatch

`--effects` selects `effects.ts`. Its Node reference uses `Buffer` to check
hex output independently. Every ZX mode uses the actual `bytes` module. The
four candidate lowerers replace one body, `visit`. A fifth mode, `adaptive`,
replaces `scan-only` here. Its wrapper starts the first 128 visits in the
portable executor. On the next synchronous closure it compiles a single
Cranelift variant and records the target function ID. Each matching call
uses the current closure and its live captures. A new target enters the
portable body before any effect. Compilation failure stops the experiment.

The visitor ABI passes a context and four C function pointers for allocation,
invocation, reading and throwing. One register in a runtime frame roots the
allocated array through reentry. The generated code holds only scalars and
reads the array through the runtime after the callback returns. Exceptions
unwind through the ordinary runtime handler. Every 257th allocation starting
with the first forces collection during profiling. Compare ordered output,
module calls, mutations, object identity, throws and recursive visits. Run
30 additional adaptive processes with forced collection to check the same
tier counts and measure compilation pauses. Separate heap runs use normal GC.

Five separate profile processes request retirement inside a live callback.
The request removes the entry from dispatch immediately. A recursive call
uses the portable body while the old visitor finishes. The next dispatch
checks the runtime frame chain before freeing executable memory. This also
handles nonlocal returns from the callback or visitor. A final-call request
leaves cleanup to the library destructor. The harness checks the exact split
between compiled and portable visits, deferred releases and shutdown cleanup
as well as all outputs. This assumes one synchronous runtime thread and no
suspended frames. It does not establish safe retirement for asynchronous code.

The runner sees a native wrapper even when that wrapper calls `zx_interpret`.
Read `tier.cold` and `tier.misses` for the actual portable visits and
`tier.promoted` for JIT visits. `effects` counts only visits handled by the
candidate. Count code bytes separately from the allocator's pages, the
shared library and the compiler's working memory.

## Boundary and limitations

The C adapter passes fixed-width words to the private Rust library. It owns
the input records through compilation and retains the returned JIT handle
until retirement or shutdown. Steps use five `uint32_t` fields documented in `lower.py`.
Scalar calls take two doubles and return a double. Callers get a function
pointer checked against the live closure's ID, signature and capture count.
Only pure scalar targets are allowed. The shared optimizer now inlines both
private calls in `difference` before serialization. The fixture still passes
a live function to `apply` and checks both target identities. A scan receives
a borrowed byte pointer, length, numeric limit and
error flag. It cannot call a function or retain the pointer. Out-of-range
reads fail the probe. General JS property behavior remains in the SDK.

The visitor requires an acyclic graph with one two-number array, a numeric
callback result and numeric reads. It can invoke captured closures. Their
bodies and all catch handlers remain generated C. Direct lowering of captured
bodies, block arguments, suspension and arbitrary host calls remains open.
The adaptive experiment requires one runtime and one eligible visitor of at
most 128 steps. JIT kernels are limited to 4 KiB of emitted machine code.
Compilation is synchronous. Normal timing runs retain the handle until shutdown.
There is no code cache or change to SDK defaults.

`arm.c` and `effects-arm.c` use freestanding callers under QEMU to check
both object backends. The first covers arithmetic, NaN, negative zero, views,
mutation and invalid reads. The second checks helper ordering and arguments,
mutation and the nonreturning throw branch. Linux exercises actual ZX
unwinding, collection and reentry. Android still needs separate validation.

The [Cranelift](https://github.com/bytecodealliance/wasmtime/tree/v29.0.1/cranelift)
crates are pinned to 0.116.1 and target-lexicon to 0.13.2. Both use Apache-2.0
WITH LLVM-exception. Cargo.lock records the transitive versions and checksums.
[LLVM](https://releases.llvm.org/19.1.0/docs/LangRef.html) is supplied by the
host toolchain. No compiler binaries are checked in. Updating these tools
requires rerunning the ABI, parity, size and timing checks on both targets.

See the [byte scan](../../../plans/zx04/native-probe.md) and
[callback and JIT results](../../../plans/zx04/reentry.md).
