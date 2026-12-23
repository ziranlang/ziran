function step(items: number[], i: number): number {
  if (i === 5000) {
    throw new RangeError("late");
  }
  return items[i % 3] + i;
}

let sum = 0;
for (let i = 0; i < 6000; i++) {
  sum += step([1, 2, 3], i);
}
console.log(sum);
