import { suite } from "./fixture.ts";

const { cases, add } = suite("6.", "complex math float");
export const floats = cases;

add(
  "3.1.6",
  "complex-float-ties",
  `double _Complex wide = 16777217.0 + 16777219.0 * I;
float _Complex narrow = wide;
assert(creal(narrow) == 16777216.0);
assert(cimag(narrow) == 16777220.0);
assert(creal(wide) == 16777217.0 && cimag(wide) == 16777219.0);`
);
add(
  "3.1.6",
  "complex-float-subnormal",
  `double _Complex wide = 0x1p-149 + 0x1p-148 * I;
float _Complex narrow = wide;
assert(creal(narrow) == 0x1p-149 && cimag(narrow) == 0x1p-148);
wide = 0x1p-151 + 0x1p-150 * I;
narrow = wide;
assert(creal(narrow) == 0.0 && cimag(narrow) == 0.0);`
);
add(
  "3.1.7",
  "real-to-complex-negative-zero",
  `volatile double zero = -0.0;
float _Complex value = zero;
assert(creal(value) == 0.0 && signbit(creal(value)));
assert(cimag(value) == 0.0 && !signbit(cimag(value)));`
);
add(
  "5.2.2",
  "complex-float-call-memory",
  `double _Complex input = 16777217.0 + 16777219.0 * I;
float _Complex value = narrow(input);
float _Complex stored[2] = {value, -value};
assert(creal(stored[0]) == 16777216.0);
assert(cimag(stored[0]) == 16777220.0);
assert(creal(stored[1]) == -16777216.0);
assert(cimag(stored[1]) == -16777220.0);`,
  "static float _Complex narrow(double _Complex value) { return value; }"
);
add(
  "5.5",
  "complex-typed-arithmetic",
  `float _Complex a = 2 + 3 * I, b = 4 + 2 * I;
float _Complex sum = a + b, difference = a - b, product = a * b;
float _Complex quotient = a / b;
assert(creal(sum) == 6 && cimag(sum) == 5);
assert(creal(difference) == -2 && cimag(difference) == 1);
assert(creal(product) == 2 && cimag(product) == 16);
assert(fabs(creal(quotient) - 0.7) < 1e-6);
assert(fabs(cimag(quotient) - 0.4) < 1e-6);
a += 1;
assert(creal(a) == 3 && cimag(a) == 3);
a -= 1;
assert(creal(a) == 2 && cimag(a) == 3);`
);

// Passing behavior alone must not hide a dependency on dynamic Math or
// arithmetic coercion. The runner also checks each compiled image.
for (const test of cases) {
  test.typedComplex = true;
}
