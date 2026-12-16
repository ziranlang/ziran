# NumPy 2.2.4 compatibility: upstream/local C99 research, license and fit

Scope: pinned NumPy 2.2.4 compatibility for `modules/numpy`
([ziran/numpy](https://git.waozi.xyz/ziran/numpy)) per
[modules/compatibility.md](../../../modules/compatibility.md) and
[modules/repositories.md](../../../modules/repositories.md). Reference
semantics were observed empirically by running the local CPython NumPy
2.2.4 installation (`/usr/lib/python3/dist-packages/numpy`, package files
matching the sha256 pins recorded in the coverage inventory) together with the
upstream documentation and focused tagged constructor and pocketfft source
reads cited below. No upstream source text was imported for this milestone,
and no clean-room provenance is claimed for pre-existing module code; this
document records observed upstream behavior and this milestone's own edits only.

## Baseline and inventory

Measured quiet-window baseline before this milestone (all backends agree):

- `numpy: 564/564 behavior cases pass; 0 fail; 564/605 features exercised
  (93.22%); 41 untested.`
- The 605-entry inventory denominator in
  [inventory.json](./inventory.json) is unchanged by this work; probes only
  attach observations to existing features.
- The 41 unprobed features at baseline: apply_along_axis, apply_over_axes,
  c_, char, core, ctypeslib, dtypes, emath, exceptions, f2py, flatiter,
  fromfunction, frompyfunc, get_include, index_exp, info, lib, ma, mgrid,
  ndenumerate, ndindex, nditer, nested_iters, ogrid, random, r_, rec,
  recarray, record, s_, show_config, show_runtime, strings, test, testing,
  typing, ufunc, vectorize, ndarray.itemset, ndarray.newbyteorder,
  ndarray.ptp.

## Upstream code assessment (license, portability, fit)

### NumPy 2.2.4 C internals

- License: BSD-3-Clause. License-compatible with this module's BSD-3-Clause
  file, but importing source would require retaining upstream notices and
  tracking upstream churn. LICENSE.txt was read at the v2.2.4 tag (NumPy
  Developers copyright header plus the three redistribution clauses); no
  upstream source text was imported into the module, and the provenance of
  pre-existing module code is not re-asserted here. Upstream
  project: https://github.com/numpy/numpy (BSD-3-Clause,
  https://github.com/numpy/numpy/blob/v2.2.4/LICENSE.txt), release
  https://github.com/numpy/numpy/releases/tag/v2.2.4, docs
  https://numpy.org/doc/2.2/.
- Portability: the upstream C tree is not plain portable C99. The published
  tree layout for the v2.2.4 tag
  (https://github.com/numpy/numpy/tree/v2.2.4/numpy/_core/src) mixes
  hand-written C with SIMD-intrinsic, generated-dispatch and vendored-C++
  areas (pocketfft). Direct read for this assessment:
  https://github.com/numpy/numpy/blob/v2.2.4/numpy/_core/src/multiarray/ctors.c
  — `_arange_safe_ceil_to_intp` (~line 3103) raises `ValueError: arange:`
  `cannot compute length` for NaN and `OverflowError: arange: overflow while
  computing length` outside `npy_intp`; `PyArray_Arange` (~3128) casts `start`
  and `start + step` through the target dtype's setitem before the typed inner
  loop; `_calc_length` (~3215) reuses the same safe-ceil guard. The rest of
  the tree stays structural: v2.2.4 `.gitmodules` additionally vendors
  `svml`, `x86-simd-sort`, `highway`, `pythoncapi-compat` and `vendored-meson`
  submodules. Every upstream layer is
  also coupled to NumPy's own object model (`PyArrayObject`, `npy_intp` dtype
  machinery, Python C-API refcounting, `import_array`). The Ziran adapter stores flat
  row-major leaves in the `zx_value` runtime with shape/dtype metadata as
  plain values, so upstream array cores cannot be linked without a shim
  emulating most of NumPy itself. Fit: poor; semantics-only reuse.
- Random: `numpy/random` is a separate C extension (MT19937 + Generator
  architecture). Reproducing NumPy-exact streams requires the MT19937 core
  plus NumPy's SeedSequence; this is a known open gap, not a fallback —
  `random` stays listed as unprobed until implemented for real.

### Netlib LAPACK / BLAS

- License: BSD-3-Clause (compatible; https://www.netlib.org/lapack/ and
  https://www.netlib.org/blas/), but the reference implementation is Fortran
  with f2c/LAPACKE C wrappers, column-major layouts and its own memory/ABI
  conventions (LAPACK_WORK_MEMORY, workspace queries).
- Fit: embedding Netlib sources would vendor a large Fortran tree next to
  maintainable portable kernels and fight the adapter's row-major `zx_value`
  tensors. Rejected in favor of the owner's `math/ziran_linalg.h` dense core
  (complex SVD,
  symmetric/Hermitian eigendecomposition, triangular solves), which
  `numpy_linalg_dense.h`, `numpy_linalg_svd.h` and `numpy_linalg_eigen.h`
  already bind. Dense kernels stay upstream of NumPy in `ziran/math`; NumPy
  owns only array shapes and dtype rules per compatibility.md.

### FFTPACK / pocketfft

- Upstream NumPy 2.2.4 uses pocketfft_hdronly.h, the C++11 header-only
  pocketfft implementation (BSD-3-Clause,
  https://github.com/mreineck/pocketfft), read at the pinned v2.2.4
  submodule commit 33ae5dc94c9cdc7f1c78346504a85de87cadaa12 (`.gitmodules`
  records `numpy/fft/pocketfft` as a submodule): `pocketfft_hdronly.h` there
  is 3635 lines and requires C++11, and the pinned LICENSE.md carries the
  Max-Planck-Society three-clause BSD license. Vendoring would import a
  notice-bearing C++ tree for results the coverage
  suite checks at tolerance. `numpy_signal.h` implements the
  NumPy-observable fft/ifft/rfft/fftfreq/rfftfreq contracts directly in C99
  (`double complex` DFT). Small-N exactness is verified against the reference
  interpreter. Open gaps: large-N performance and worst-case accuracy relative
  to pocketfft remain unmeasured; adopting upstream pocketfft stays an option
  only if those become requirements.

### Reuse choices actually made

| Capability | Reuse | Where |
| --- | --- | --- |
| Dense linalg (svd/eig/solve/tensors) | `ziran/math` `ziran_linalg.h` | `numpy_linalg_dense.h`, `numpy_linalg_svd.h`, `numpy_linalg_eigen.h` |
| Calendar math for datetime64/busday | `ziran/time` `gregorian.h` | `numpy_dates.h` |
| IEEE-754 bit patterns for npy/npz/half | `ziran/bytes` `ieee754.h` | `numpy_io.h`, `numpy_methods.h` |
| Python value protocol (args, tuples, exceptions) | `ziran/python` | `py_numpy.h` via `py_common.h` |
| Everything else (ufuncs, indexing, dtype rules, fft, io) | local C99 | `modules/numpy` headers |

Shared module paths are owned by their own packages (`modules/math`,
`modules/bytes`, `modules/time`); this milestone changes nothing in them, per
coordination with the owners.

## Observed upstream semantics (pinned NumPy 2.2.4, empirical)

Upstream values below were confirmed by running the pinned interpreter;
Ziran-side agreement was measured in the full 580-case run (command
f37e7ea41b74aedc15ce0e8e8c8f13bc849e: both Python backends 580/580, five
other frontends blocked on compile issues). The typed-ufunc metadata and
emath fixes are in-tree pending the next measured run.

- `np.arange`: int inputs with no float dtype produce `int64` with exact
  integral counts (`arange(5,1,-2)` → `[5,3,1]`); float inputs produce
  `float64` computed as `start + i*step`; explicit dtype casts every element
  (including integer wraparound such as `uint8`:
  `arange(254,260,dtype=uint8)` → `[254,255,0,1,2,3]`). With an integer
  dtype the start scalar is cast strictly and the step weakly on the first
  in-loop addition, so `arange(-1,3,dtype=uint8)` raises `OverflowError` on
  the start cast, `arange(0,5,dtype=uint8)` yields `[0,1,2,3,4]` (length 5:
  the unit step converts to `uint8`), and a step that overflows mid-iteration
  truncates (`arange(0,5,300,dtype=uint8)` → `[0]`) — observed against the
  pinned upstream interpreter and consistent with the upstream `ctors.c`
  structure quoted above (safe-ceil length guard, first-two-element dtype
  cast before the typed fill loop). Open gap: float-source provenance (`np.array([3.0])`
  infers `int64` when the compiler boxes integral float literals as
  integers) is a generic numeric issue owned above this module; dtype
  inference is therefore not claimed complete.
- `np.array`/`np.asarray` copy tri-state: default `array` always copies;
  `copy=None`/`asarray` reuse a matching array; `copy=False` reuses only when
  no copy is needed and otherwise raises `ValueError: Unable to avoid copy
  while creating an array as requested.`
- Dtype inference: leaves promote `str > complex128 > float64 > int64 >
  bool`; `[]` stays `float64`; complex numbers ride the `{real, imag}` props
  and must never pass through numeric casts.
- ufunc metadata (`nin`, `nout`, `identity`), `vectorize`, `frompyfunc`
  (object arrays), `fromfunction`, `apply_along_axis`, `apply_over_axes`,
  `emath` branch cuts (`sqrt(-4)` → `2j`), complex `abs` (`hypot`):
  upstream values confirmed locally; adapter agreement pending measurement.
- Iterator protocol gap: upstream `np.ndindex`, `np.ndenumerate`, `np.nditer`
  and `ndarray.flat` are lazy iterators (`__iter__` returns self; `next`
  advances, with `nditer` yielding 0-d arrays), while the adapter currently
  returns eager lists. Genuine lazy iterator support (protocol matching
  `modules/python-itertools/itertools.c`: `next` returns `{done, value}` and
  `__iter__` returns self, implemented inside NumPy-owned C99) is planned
  work; the resulting 0-d-array-vs-scalar comparison mismatch in the `nditer`
  probe stays visible until that lands, and value-only comparisons must be
  labeled limited with separate type/shape/lazy/exhaustion checks. Generic
  iterator consumption in the runtime belongs to the compiler owner
  (coordinator SDK 1bb21ebfb5ad6ef318de78306dc1af4d516e23c2).
- Guards (non-finite `arange` bounds, maximum-size cap) were observed only as
  uncaught-traceback lines; exception message and args text is not observable
  through the frontend drivers, so guard message semantics stay unverified.
  `np.float64(2.5).item` currently raises `TypeError`: an open failure kept
  visible rather than explained away.
- Removed-in-2.0 members (`ndarray.itemset`, `ndarray.newbyteorder`,
  `ndarray.ptp`) stay unimplemented: upstream raises `AttributeError`, and
  they remain open gaps rather than being faked.

## Probes added (existing features only, no denominator change)

- `numpy_types.ts`: array dtype inference, array copy tri-state, arange
  dtype/length (`array`, `arange`).
- `numpy_options.ts`: ufunc metadata and identity kinds, vectorize,
  frompyfunc, fromfunction, apply_along_axis, apply_over_axes, exceptions
  namespace kinds (`ufunc`, `vectorize`, `frompyfunc`,
  `fromfunction`, `apply_along_axis`, `apply_over_axes`, `exceptions`).
  Pinned-upstream identity kinds verified by direct read of the pinned
  interpreter: numeric for `add` 0 / `multiply` 1 (plus `hypot`, `gcd`, the
  bitwise trio, `logaddexp(-2)`), boolean `True`/`False`/`False` for
  `logical_and`/`logical_or`/`logical_xor`, and `None` for the other 86
  ufuncs; all 98 exports now declare these kinds (86 `number | null`,
  3 `boolean`, 9 `number`) and always assign explicit `null` identities.
- `numpy_index.ts`: flatiter, ndenumerate, ndindex, nditer (`flatiter`,
  `ndenumerate`, `ndindex`, `nditer`).
- `numpy_math.ts`: emath branch cuts, complex abs (`emath`, `abs`).

## Remaining gaps (open work, no new exclusions)

The first 581-case six-frontend run, managed command
`9443ee611c02df39cc5b77daa7c92f253533`, is recorded in
`/tmp/ziran-numpy581-all-frontends.json`. Python ZX, Python native and
JavaScript passed 581/581 each. Lua passed 580/581. TypeScript, Java and C
failed to compile the complete driver: missing optional argument declarations
and malformed C calls in the new copy probes prevented comparisons. Its
aggregate result is 0/581, with the original 605-name inventory, 576 names
exercised and 29 untested.

After correcting declarations, C/Java probe calls and explicit-nil copy
handling, managed `a890e1e847da52f8cec6f9401a3a4f01fbb1` recorded
`/tmp/ziran-numpy581-corrected.json`: 580/581 aggregate, six execution paths
passing 581/581 each and TypeScript passing 580/581. The remaining copy
observation exposes TypeScript padding omitted optional arguments at the
generic C99 bound-function boundary. The coordinator independently reproduced
that behavior outside NumPy and owns its compiler fix. No cases were removed.

With generic call-arity and driver escaping fixes in SDK
`f3bccda67f3a3745d416ed62f359a3166b76cc45`, managed
`7707a1ddcb52bf324e6e0047e073cae15e2f` passes 581/581 on every required
backend: six Linux ZX frontends and Python native. The result at
`2026-12-16T15:43:30.624Z` is `/tmp/ziran-numpy581-final.json`, retaining
605 names, 576 exercised and 29 untested. Frozen imports SHA-256:
`bb052b1796def0e39efb5c4333e6271331679dd382da1993769b9f2af53a3ba9`.
Capture SHA-256:
`7f8903b27d5baa5672ba66c18ed88d511e1899becac938b679ec5c229af4c4f8`.
The value-only iteration limitations above remain open despite these passes.

Module `479d30e999fd027e97c97d4d3ec51da57334844b` is pushed; CI was not
checked. Managed `f3db658b74cef89dca9fe513cb2c5f7b3984` rebuilds both
entries from committed NumPy module sources and verifies the staged package
at `/tmp/ziran-numpy-479d30e-staged`. It records local toolchain and Python
peer changes, so the build is not publishable. No package, site or release
was published and no application was installed.

Earlier measurement: the full 580-case run (command
f37e7ea41b74aedc15ce0e8e8c8f13bc849e) passed all 580 cases on both Python
backends and exercised 576/605 features, leaving 29 untested — c_, char, core,
ctypeslib, dtypes, f2py, get_include, index_exp, info, lib, ma, mgrid,
nested_iters, ogrid, random, r_, rec, recarray, record, s_, show_config,
show_runtime, strings, test, testing, typing, ndarray.itemset,
ndarray.newbyteorder, ndarray.ptp. The 12 newly covered features
(apply_along_axis, apply_over_axes, emath, exceptions, flatiter, fromfunction,
frompyfunc, ndenumerate, ndindex, nditer, ufunc, vectorize) were exercised
by that run. The later 581-case result above verifies the typed-ufunc identity
declarations and emath invoke fixes across all seven required paths.
Largest real implementation gaps: random
(MT19937/SeedSequence), char/strings, ma, rec/recarray/record, dtypes
namespace (`Float64DType` classes), mgrid/ogrid/r_/c_/s_/index_exp subscript
helpers, nested_iters, show_config/show_runtime/get_include/info (platform
introspection), test/testing/typing/f2py/ctypeslib namespaces, plus the open
float-source provenance and `scalar.item` failures noted above. None are
excluded from the denominator.
