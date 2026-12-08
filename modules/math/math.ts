// Portable numeric helpers. Tao numbers use IEEE-754 doubles; integer
// algorithms round their intermediate divisions explicitly.

export function twice(value: number): number {
  return value * 2;
}

export function abs(value: number): number {
  if (value < 0) {
    return -value;
  }
  return value;
}

export function sign(value: number): number {
  if (value > 0) {
    return 1;
  }
  if (value < 0) {
    return -1;
  }
  return 0;
}

export function min(a: number, b: number): number {
  if (a < b) {
    return a;
  }
  return b;
}

export function max(a: number, b: number): number {
  if (a > b) {
    return a;
  }
  return b;
}

export function clamp(value: number, low: number, high: number): number {
  if (value < low) {
    return low;
  }
  if (value > high) {
    return high;
  }
  return value;
}

// base raised to a whole non-negative exponent; negative exponents are 0.
export function pow(base: number, exponent: number): number {
  if (exponent < 0) {
    return 0;
  }
  let b = base;
  let e = exponent;
  let result = 1;
  while (e > 0) {
    if (e % 2 === 1) {
      result = result * b;
    }
    e = Math.floor(e / 2);
    if (e > 0) {
      b = b * b;
    }
  }
  return result;
}

export function gcd(a: number, b: number): number {
  let x = a;
  let y = b;
  if (x < 0) {
    x = -x;
  }
  if (y < 0) {
    y = -y;
  }
  while (y !== 0) {
    let t = x % y;
    x = y;
    y = t;
  }
  return x;
}

// Least common multiple; 0 for any zero argument.
export function lcm(a: number, b: number): number {
  if (a === 0 || b === 0) {
    return 0;
  }
  let x = a;
  let y = b;
  if (x < 0) {
    x = -x;
  }
  if (y < 0) {
    y = -y;
  }
  let g = x;
  let r = y;
  while (r !== 0) {
    let t = g % r;
    g = r;
    r = t;
  }
  return (x / g) * y;
}

// Floor square root; negative inputs are 0.
export function isqrt(value: number): number {
  if (value < 1) {
    return 0;
  }
  let n = value;
  let bit = 1073741824;
  let root = 0;
  while (bit > n) {
    bit = Math.floor(bit / 4);
  }
  while (bit !== 0) {
    if (n >= root + bit) {
      n = n - root - bit;
      root = Math.floor(root / 2) + bit;
    } else {
      root = Math.floor(root / 2);
    }
    bit = Math.floor(bit / 4);
  }
  return root;
}

// Division rounding toward positive infinity; 0 for a zero divisor.
export function div_ceil(a: number, b: number): number {
  if (b === 0) {
    return 0;
  }
  return Math.ceil(a / b);
}

// Linear interpolation; t is a percentage from 0 to 100.
export function lerp(a: number, b: number, t: number): number {
  return a + ((b - a) * t) / 100;
}

// Integer half, rounded toward zero.
export function half(value: number): number {
  return value < 0 ? -Math.floor(-value / 2) : Math.floor(value / 2);
}
