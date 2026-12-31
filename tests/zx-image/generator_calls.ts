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
      }
    };
  }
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
// ---
// A loop whose test suspends resumes in the test, also after continue and in finally.
async function ready(n: number) {
  return n;
}
function* scopes(): Generator<number, number, number> {
  const kept: (() => number)[] = [];
  for (let i = 0; (yield i) && i < 3; i++) {
    kept.push(() => i);
    if (i === 1) {
      continue;
    }
  }
  outer: while ((yield 10) || (yield 11)) {
    do {
      if (yield 12) {
        continue outer;
      } else {
        break outer;
      }
    } while (yield 13);
  }
  return kept.reduce((sum, value) => sum * 10 + value(), 7);
}
function* failing(): Generator<number, string, boolean> {
  let n = 0;
  try {
    while (yield n++) {
      try {
        if (n > 2) {
          throw new Error("x");
        }
      } finally {
        n += 10;
      }
    }
  } catch {
    return "caught" + n;
  } finally {
    console.log("closed");
  }
  return "never";
}
async function* numbers() {
  let i = 0;
  while (await ready(i < 3 ? 1 : 0)) {
    yield i++;
  }
}
const steps = scopes();
console.log(
  [0, 1, 1, 1, 1, 0, 1, 1, 0, 0].map((v) => JSON.stringify(steps.next(v).value)).join()
);
const tests = failing();
console.log(tests.next().value, tests.next(true).value, tests.next(true).value);
(async () => {
  let n = 3;
  while (await ready(n)) {
    n--;
    if (n === 1) {
      continue;
    }
    console.log(n);
  }
  do {
    n++;
  } while ((await ready(n)) < 3);
  for (; (await ready(n)) < 5; n++) {
    console.log("for", n);
  }
  for await (const value of numbers()) {
    console.log("item", value);
  }
})();
