# Numbers and math checks

The [coverage page](https://ziran.run/coverage?category=Numbers%20%26%20math)
counts numerical comparisons separately from Python-compatible library APIs.
A percentage on a numerical report describes the listed inputs. For example,
the IEEE 754 tests exercise every binary16 bit pattern in both byte orders.
The binary32 and binary64 tests use boundary values and seeded samples.
NaNs are compared by class, so the result says nothing about NaN payloads.

## Reproduce the native reports

From the SDK root on Linux, use a C99 compiler named `cc`, Node.js and Python
with NumPy 2.2.4 and mpmath 1.3.0. The runner compiles the shared math code
with fast math disabled and uses a temporary directory for its binaries.

```sh
python3 tests/coverage/numerics/run.py
```

A successful run writes [the report](../../../website/site/assets/numerics.json) with
counts, reference versions, a timestamp and source hashes. The runner checks
that the sources stayed unchanged during measurement. The site checks those
hashes again before rendering the eight reports.

| Measurement                | Reference and acceptance rule                                                                                             |
| -------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| Floating-point interchange | Compare bytes with Python `struct`, including the sign of zero.                                                           |
| Elementary functions       | Compare 22 functions with high-precision mpmath values within two units in the last place.                                |
| Summation                  | Compare with an exact rational sum rounded once to binary64.                                                              |
| Number conversion          | Compare decimal and integer parsing with native C and check shortest decimal digits against Python.                       |
| BLAS                       | Compare complex matrix products with NumPy.                                                                               |
| LAPACK                     | Check solutions, factorizations, singular values, pseudoinverses and eigenpairs against NumPy or mathematical identities. |
| ECMAScript numbers         | Compare nine operations with Node.js, preserving signed zero and comparing NaNs by class.                                 |
| Integer arithmetic         | Compare GCD, LCM and integer square root with Python integers.                                                            |

Matrix checks use absolute and relative tolerances of `1e-12`. For example,
a QR factorization must reconstruct the input and have orthonormal columns.
This allows different valid choices of column phases.

## Reproduce the public API results

```sh
npm run coverage:random -- --output "$TMPDIR/random-coverage.json"
npm run coverage:numpy -- --output "$TMPDIR/numpy-coverage.json"
```

The [library runner](../pylibs/README.md) compares each case on six ZX
frontends and on native Python against the pinned reference. Multiple cases
can exercise the same public name. Each name earns credit only once, and
names without cases stay in the denominator even when all cases pass.
