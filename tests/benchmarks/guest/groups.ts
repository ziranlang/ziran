export function leaf(n: number): number {
  return (n * 3 + 1) * 2 - 5;
}

// A real mutable binding keeps the call indirect under numeric inlining.
export let currentLeaf = leaf;

export function replaceLeaf(next: (n: number) => number): void {
  currentLeaf = next;
}

export function alternate(n: number): number {
  return (n * 5 + 7) * 3 + 2;
}

export function rootA(n: number): number {
  let total = 0;
  for (let i = 0; i < 96; i++) {
    total += n + i;
  }
  if (n < 0) {
    return total;
  }
  return currentLeaf(n) + total + 11;
}

export function rootB(n: number): number {
  let total = 0;
  for (let i = 0; i < 64; i++) {
    total += n - i;
  }
  if (n < 0) {
    return total;
  }
  return currentLeaf(n) * 2 + total + 19;
}
