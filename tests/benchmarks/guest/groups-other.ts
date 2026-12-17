export function leaf(n: number): number {
  return (n * 4 + 3) * 2 - 9;
}

export function alternate(n: number): number {
  return (n * 7 + 5) * 3 + 4;
}

export function rootA(n: number): number {
  let total = 0;
  for (let i = 0; i < 96; i++) {
    total += n + i;
  }
  if (n < 0) {
    return total;
  }
  return leaf(n) + total + 11;
}

export function rootB(n: number): number {
  let total = 0;
  for (let i = 0; i < 64; i++) {
    total += n - i;
  }
  if (n < 0) {
    return total;
  }
  return leaf(n) * 2 + total + 19;
}
