// Mix calls, indexed loads, branches and arithmetic in the repeated-step interpreter.
function walk(values: number[], i: number, state: number): number {
  const value = values[(i + state) & 255];
  if ((value & 7) === 3) {
    return (value * 11 + i) & 65535;
  }
  return ((state ^ value) + i) & 65535;
}

const values: number[] = [];
for (let i = 0; i < 256; i++) {
  values.push((i * 71 + 15) & 255);
}
let state = 15;
for (let i = 0; i < 160000; i++) {
  state = walk(values, i, state);
}
console.log(state);
