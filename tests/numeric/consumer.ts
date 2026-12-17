import { print } from "ziran";

// A second frontend consumer: scalar state, mixed integer/double arithmetic,
// conditional loop-carried totals and an unsigned result above signed i32.
export function walk(count: number, seed: number): number {
  let state = seed >>> 0;
  let total = 0;
  for (let i = 0; i < count; i++) {
    state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
    const value = state & 1023;
    if (state & 1) {
      total += value * 0.5;
    } else {
      total -= value * 0.25;
    }
  }
  return total + state;
}

export function main() {
  print(walk(0, -1));
  print(walk(1, 0));
  print(walk(7, 0x7fffffff));
  print(walk(1000, -1));
  print(walk(3000, 17));
}
