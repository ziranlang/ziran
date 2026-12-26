# Android NDK behavior

Run `npm run coverage:android-ndk -- --report "$TMPDIR/ndk.json"` on Linux x86-64.
`--inventory-only` still checks the pinned symbols without compiling or awarding credit.
The denominator includes all 18,453 versioned entries across four ABIs.

The reference uses r28c Clang targeting API 35 with builtins disabled. The harness
checks each unresolved call in the original object and its definition after linking
against the pinned static NDK archives. Bionic provides `ldexp` in libc and the
remaining tested math functions in libm. Linux provides startup and stdout. The SDK's
shared objects are link stubs and never supply reference behavior.

The libc checks cover ASCII classification, case conversion, integer arithmetic,
byte and wide strings, and memory operations. Predicates are compared as truth
values and comparisons by sign. String writes check the returned pointer and
all 12 destination elements, including padding and the untouched tail. `text`
and `wide` start each case with `abrba` followed by seven zero elements. The
reference calls exported ctype functions directly to bypass header inlining.

The floating-point environment probes check rounding mode selection and
restoration plus explicit exception flags, including clearing a subset and
merging saved and pending flags. Each case saves and restores the environment.
Arithmetic under nondefault rounding modes and automatic exception raising
remain untested. `nextafter`, `nexttoward` and their float variants must return
the exact adjacent value in both directions.

One C99 program writes each binary64 result as two words and runs through
the ZX interpreter and native compiler. For complex
results it checks real and imaginary parts separately. For `modf`, `remquo`
and `frexp` it checks both the return value and output argument. Both must agree
with the reference on signs, including zero, and within relative tolerance 2e-6
for float or 2e-13 otherwise. Long double is compared after conversion to double.
The check covers these finite values only. It cannot establish dynamic binding,
full long double precision, device behavior or compatibility with another ABI.

`python3 tests/benchmarks/coverage/android_ndk.py` saves nine launch-to-exit
samples per executor under `tests/benchmarks/coverage`. The launch order rotates
and every result must reproduce the validated warmup. This measures the entire
program including output, with compilation excluded. Pass
`--report site/assets/android-ndk-coverage.json` to save the matching behavior
evidence from the same build and warmup.
