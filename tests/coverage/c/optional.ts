import { fixture, type Case } from "./fixture.ts";

// The system C99 compiler has complex arithmetic but no imaginary types.
// Independently evaluate the expected coefficients with its complex library.
// Only the Ziran programs use the Annex G representation and conversions.
function imaginaryCase(name: string, body: string, reference: string): Case {
  const headers = "#include <complex.h>\n#include <stdio.h>";
  const test = fixture(`api-complex-${name}`, "", body, "", headers);
  test.feature = `api/complex.h/${name}`;
  test.oracleSource = fixture(test.id, "", reference, "", headers).source;
  return test;
}

export const optional: Case[] = [
  imaginaryCase(
    "imaginary",
    `
float imaginary a[2] = {3.0f * I, -2.0f * I};
double _Imaginary b = 4.0 + 5.0 * I;
long double imaginary c = b;
assert(sizeof(a)==2*sizeof(float));
assert(sizeof(b)==sizeof(double) && sizeof(c)==sizeof(long double));
assert((double)b == 0 && (_Bool)b && !(double imaginary)9.0);
assert(sizeof(a[0]*a[1])==sizeof(float));
assert(sizeof(a[0]+1.0)==sizeof(double complex));
assert(cimag(a[0])==3 && cimag(a[1])==-2);
printf("%d %d %d %d\\n",(int)(a[0]*a[1]),(int)(c/b),(int)cimag(6/a[1]),(int)cimag(b+a[0]));`,
    `
double complex a=3*I, b=-2*I, c=5*I;
printf("%d %d %d %d\\n",(int)creal(a*b),(int)creal(c/c),(int)cimag(6/b),(int)cimag(c+a));`
  ),
  imaginaryCase(
    "_Imaginary_I",
    `
static const float _Imaginary unit = _Imaginary_I;
assert(sizeof(_Imaginary_I)==sizeof(float));
assert(unit*unit==-1 && unit==_Complex_I);
assert(creal(unit)==0 && !signbit(creal(-unit)));
double complex z=7-3*unit;
printf("%d %d %d\\n",(int)creal(z),(int)cimag(z),(int)cimag(unit));`,
    `
double complex z=7-3*_Complex_I;
printf("%d %d %d\\n",(int)creal(z),(int)cimag(z),(int)cimag(_Complex_I));`
  )
];

// C99 7.12p7: these macros advertise speed, not the availability of fma.
// Compare the actual preprocessor decision with the reference and exercise
// the corresponding fused operation where separate rounding loses the residual.
for (const [type, suffix, exponent] of [
  ["float", "f", 13],
  ["double", "", 27],
  ["long double", "l", 40]
] as const) {
  const name = `FP_FAST_FMA${suffix.toUpperCase()}`;
  const test = fixture(
    `api-math-${name}-capability`,
    "",
    `
#ifdef ${name}
#if ${name} != 1
#error Invalid fast FMA indicator
#endif
puts("${name}=1");
#else
puts("${name} undefined");
#endif
volatile ${type} delta=0x1p-${exponent}${suffix};
volatile ${type} a=1+delta,b=1-delta;
volatile ${type} rounded=a*b;
assert(rounded==1);
assert(fma${suffix}(a,b,-1)==-0x1p-${2 * exponent}${suffix});`,
    "",
    "#include <math.h>\n#include <stdio.h>"
  );
  test.feature = `api/math.h/${name}`;
  optional.push(test);
}
