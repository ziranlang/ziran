function total(values: number[]) {
  let sum = 0;
  for (const value of values) {
    sum += value;
  }
  return sum;
}

console.log("sum: " + total([2, 3, 5]));
console.log("count: " + ["a", "b"].length);
