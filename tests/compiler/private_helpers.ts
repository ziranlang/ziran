function equal(a: any, b: any) {
  return a === b;
}

function second(a: any, b: any) {
  return b;
}

function smaller(a: number, b: number) {
  return a + 1 < b;
}

export function same(a: any, b: any) {
  return equal(a, b);
}

export function choose(a: any, b: any) {
  return second(a, b);
}

export function ordered(a: number, b: number) {
  return smaller(a, b);
}

function recurse(n: number): number {
  return n <= 0 ? 0 : 1 + recurse(n - 1);
}

export function nested(n: number) {
  return recurse(n);
}

export function effects() {
  let n = 0;
  return second(++n, ++n) + n;
}

export function identity() {
  const a = {};
  return (
    same(a, a) && !same(a, {}) && same(-0, 0) && !same(NaN, NaN) && !ordered(NaN, 1)
  );
}
