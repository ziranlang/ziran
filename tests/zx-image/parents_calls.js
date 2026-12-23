// Calls of methods that instances find on the parents of their classes: 129 extends
// 128. Every loop runs long enough for the runner's repeated form.
import { instance, parentOf } from "./parents_calls.c";

function shapeParent(kind) {
  return {
    scale: function (factor) {
      return factor === undefined ? -1 : this.size * factor;
    },
    label: function () {
      return "shape " + this.size;
    },
    count: function () {
      return arguments.length + this.size;
    },
    rest: function (first, ...others) {
      return first + others.length + this.size;
    }
  };
}

function squareParent(kind) {
  return {
    label: function () {
      return "square " + this.size;
    }
  };
}

function make(kind, size) {
  const it = instance(kind);
  it.size = size;
  return it;
}

function total(it, rounds) {
  let sum = 0;
  for (let i = 0; i < rounds; i++) {
    sum += it.scale(i & 3);
  }
  return sum;
}

function labels(it, rounds) {
  let last = "";
  for (let i = 0; i < rounds; i++) {
    last = it.label();
  }
  return last;
}

const kept = [shapeParent, squareParent];
const shape = make(128, 2);
const square = make(129, 5);
console.log(kept.length, total(shape, 1000), total(square, 1000));
console.log(labels(shape, 1000), "/", labels(square, 1000));
// Fewer and more arguments than parameters, and functions that look at all of them.
let odd = 0;
for (let i = 0; i < 1000; i++) {
  odd += square.scale() + square.scale(2, 9, 9) + square.count(1, 2, 3) + square.rest(1, 2, 3);
}
console.log(odd);

// A record's own field comes first, also when it arrives after calls.
const other = make(129, 7);
other.label = () => "own";
console.log(labels(other, 10), "/", labels(square, 10));
delete other.label;
console.log(labels(other, 10));

// Changes of a parent count at once: a new value, a new key before the base, none.
parentOf(128).scale = function (factor) {
  return this.size + factor;
};
console.log(total(shape, 4), total(square, 4));
parentOf(129).scale = () => 1;
console.log(total(shape, 4), total(square, 4));
delete parentOf(129).scale;
console.log(total(square, 4));
// A method can replace itself while it runs.
parentOf(128).label = function () {
  parentOf(128).label = () => "second";
  return "first " + this.size;
};
delete parentOf(129).label;
console.log(square.label(), square.label(), shape.label());
// A getter is asked every time.
let asked = 0;
Object.defineProperty(parentOf(128), "label", {
  configurable: true,
  get() {
    asked++;
    return () => "got";
  }
});
console.log(labels(shape, 10), asked);
// A record with a parent of its own no longer looks at its class.
Object.setPrototypeOf(shape, { scale: () => 100 });
console.log(total(shape, 3), total(square, 3));
// Another parent for the base class.
Object.setPrototypeOf(parentOf(129), { scale: () => 7 });
console.log(total(square, 3), total(make(128, 1), 3));
// A setter that a parent gets later takes the next new field.
Object.defineProperty(parentOf(128), "size", {
  configurable: true,
  set(value) {
    asked = value;
  }
});
console.log(Object.keys(make(128, 42)).length, asked);
delete parentOf(128).size;
console.log(make(128, 43).size, asked);
