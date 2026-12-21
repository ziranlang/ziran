import { print } from "ziran";

// Method calls, construction, super reads and iteration: the lowering sites
// that use CALL_THIS and CONSTRUCT.
class Counter {
  constructor(start) {
    this.total = start;
  }
  add(value) {
    this.total += value;
    return this;
  }
  get doubled() {
    return this.total * 2;
  }
}

class Step extends Counter {
  constructor(start) {
    super(start);
  }
  add(value) {
    return super.add(value + 1);
  }
}

export function main() {
  let check = 0;
  const counter = new Counter(0);
  for (let i = 0; i < 3000000; i++) {
    counter.add(i & 7);
  }
  check += counter.total;
  for (let i = 0; i < 300000; i++) {
    check += new Step(i).add(1).doubled & 1;
  }
  const items = [];
  for (let i = 0; i < 1000; i++) {
    items.push(i);
  }
  for (let round = 0; round < 300; round++) {
    for (const item of items) {
      check += item & 3;
    }
  }
  print(check);
}
