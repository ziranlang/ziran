// Generators call their iterators' next, throw and return methods directly,
// not through Function.prototype.call. Each case below a separator line is
// compiled on its own.
function* inner() {
  yield 1;
  yield 2;
}
function* outer() {
  yield* inner();
  yield 3;
}
console.log([...outer()].join());
// ---
const log: string[] = [];
const source = {
  [Symbol.iterator]() {
    let i = 0;
    return {
      next: () => ({ value: i++, done: i > 5 }),
      return: () => {
        log.push("closed");
        return { value: undefined, done: true };
      },
    };
  },
};
function* firstTwo() {
  for (const x of source) {
    if (x > 1) break;
    yield x;
  }
}
console.log([...firstTwo()].join(), log.join());
// ---
function* catcher() {
  try {
    yield 1;
  } catch (e) {
    yield `caught ${e}`;
  }
}
function* delegate() {
  yield* catcher();
}
const d = delegate();
d.next();
console.log(d.throw("boom").value, d.next().done);
// ---
function* counting() {
  try {
    yield 1;
    yield 2;
  } finally {
    console.log("finally");
  }
}
function* wrapper() {
  yield* counting();
}
const w = wrapper();
w.next();
console.log(w.return(9).value);
// ---
(Function.prototype as any).call = () => {
  throw new Error("Function.prototype.call was used");
};
function* plain() {
  yield* [1, 2];
  for (const x of new Set([3])) yield x;
}
console.log([...plain()].join());
