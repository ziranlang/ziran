# ZX01 typed execution checks

Run from the SDK root on little-endian Linux x86-64 with the web build tools,
Clang 19, Node 22, Python 3.11+ and the pinned npm dependencies. Each SDK
argument names a directory containing `ziran-compile` and `ziran-run`. Use a
fresh external folder per preparation and preserve it for measurement. Prepare
the control before editing the shared AOT helpers. Packaging compiles the
checkout's `src/zx/compiled.c` and resolves host providers from the checkout.

```sh
python3 -B tests/benchmarks/typed/run.py prepare "$before" "$work/control"
python3 -B tests/benchmarks/typed/run.py prepare "$after" "$work/candidate"
flock "$lock" python3 -B tests/benchmarks/typed/run.py measure \
  "$work/control" "$work/candidate" "$work/comparison.json"
```

For a backend-only change, append `--images "$work/control"` to the second
prepare command. This regenerates only the native program libraries. The
runner, images, native providers, web workers and reference outputs must match
the control. Use `--aot-root PATH` with `--images` to point to the matching
SDK helper sources if the live checkout has moved on. For a frontend change,
compare the same source files and inspect the resulting image hashes and
integer instructions. The report includes artifact hashes and call counts by
module for each mode.

To isolate a frontend change, prepare its images once. Then compile them with
one fixed backend, borrowing the control's Linux providers only after verifying
that the library names, entry points and flags still match. Use the same
backend and helper sources for both sides.

```sh
python3 -B tests/benchmarks/typed/run.py prepare "$before" "$work/recompiled" \
  --images "$work/candidate" --providers "$work/control"
```

- The C99 probe checks signed and unsigned conversions, shifts, wraparound,
  the first and last words and writes through overlapping byte and word
  pointers. Clang supplies the reference for the app and its Lua caller.
- The signed-i32 division/remainder probe checks 90 nonzero-divisor boundary
  pairs and 1,000 deterministic random pairs, including zero dividends, both
  signs and `INT32_MIN / -1`. Python supplies the independent reference using
  unbounded division truncated toward zero, forming the remainder before
  wrapping the quotient to signed32. ZX01 defines the overflow pair as
  `INT32_MIN` with zero remainder; the guest probe is never compiled as a
  native C99 oracle. Preparation checks the saved image in portable, AOT and
  browser modes with the existing execution profiles. This is a correctness
  check and adds no timed case. Use fresh preparation folders so the frozen
  input manifests include the new probe. It checks C99 expression semantics
  without assuming which arithmetic instructions the frontend selects.
- Node supplies independent output for the JavaScript conversion and mutable
  view probes and the [numeric and callback fixtures](../backends/README.md).
  The JavaScript probes cover loop-carried type changes, signed and unsigned
  joins, wide sums, BigInt coercion errors and live objects across collections.
  Word remainder cases cover signed masks, unsigned shifts, mixed boundaries,
  negative zero observed through its reciprocal, zero-divisor NaN, unproved
  fractional and infinite operands, one-time object coercions, BigInt results
  and errors, and branch/backedge type changes against the Node reference.
  The callback reference uses Node's Buffer for hex encoding. The ZX fixtures
  call the actual C99 bytes module. Web verification runs the saved images in
  Node, including the production Lua C/Wasm provider for the Lua consumer.
- The Linux host opens a separately staged TSX and C99 guest through
  `openPinnedEmbeddedFile`. The two replies include an unsigned scan checked
  in Python and a C99 checksum checked by Clang. The guest has no native
  library. The host is checked both portably and with AOT. Host counters
  describe only the host. The guest measurement uses the same portable host,
  runner and providers for both images and an empty executable search path.
  It does not measure Android or adaptive compilation.

Each timing includes a fresh process, loading, execution, output capture and
exit. Nine pairs alternate order on one CPU. Every output must match. Profiles
and web checks are separate. Ratios above one mean the candidate took longer.
Identical artifacts are a control for variation. These process timings are
separate from the warm export calls in [cleverWASM](../cleverwasm/README.md).

## Constant arithmetic

Run `python3 -B tests/benchmarks/typed/constants.py --save "$TMPDIR/before-fold"`
before changing the compiler. After rebuilding, run
`python3 -B tests/benchmarks/typed/constants.py --before "$TMPDIR/before-fold"`.
The loops exercise unit conversions, bit masks and offsets in JavaScript and
Lua. The C99 case checks that simplifying integer expressions preserves a counter
update even when its result is masked by zero. Each program runs 250,000 iterations. The script checks every checksum
against an independent integer calculation, alternates the two images on the
same Linux runner and reports median launch-to-exit time over 20 runs after two
warmups. This measures execution of the images, including startup. It does not
measure compilation or native LLVM performance.
