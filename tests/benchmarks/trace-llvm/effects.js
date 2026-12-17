import { print } from "ziran";

function walk(cell, values) {
  let total = 0;
  for (let i = 0; i < values.length; i++) {
    total += cell.step(values[i]);
  }
  return total;
}

function apply(fn, values) {
  let total = 0;
  for (let i = 0; i < values.length; i++) {
    total += fn(values[i]);
  }
  return total;
}

function plus(value) {
  return value + 3;
}

function minus(value) {
  return value - 5;
}

function main() {
  const values = new Array(240000).fill(3);
  const first = {
    delta: 7,
    step(value) {
      return value + this.delta;
    }
  };
  const second = {
    delta: 13,
    step(value) {
      return value - this.delta;
    }
  };
  print(walk(first, values), walk(second, values), walk(first, values));
  print(apply(plus, values), apply(minus, values), apply(plus, values));
  let effects = 0;
  const keep = { value: 37 };
  values[180001] = {
    valueOf() {
      effects++;
      first.step = function (value) {
        return value - this.delta;
      };
      // Cross collection thresholds without replacing the captured object.
      const allocated = [];
      for (let i = 0; i < 25000; i++) {
        allocated.push({ value: i });
      }
      keep.value += allocated[24999].value;
      return 3;
    }
  };
  print(walk(first, values), effects, keep.value);
  print(walk(first, values));
}

main();
