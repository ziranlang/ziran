// Endless recursion through the language's own functions stops with a RangeError.
const plain = (n) => 1 + plain(n + 1);
function* delegated(n) {
  yield* delegated(n + 1);
}
const sorted = (n) => [2, 1].sort((a, b) => sorted(n + 1) - a + b);
const mapped = (n) => [1].map(() => mapped(n + 1));
const text = (n) => ({ toString: () => `${text(n + 1)}` });
const json = (n) => ({ toJSON: () => JSON.stringify(json(n + 1)) });
function guarded(n) {
  try {
    return guarded(n + 1);
  } finally {
    n = 0;
  }
}
class Walk {
  *[Symbol.iterator]() {
    yield* new Walk();
  }
}

for (const [name, start] of Object.entries({
  plain: () => plain(0),
  delegated: () => [...delegated(0)],
  sorted: () => sorted(0),
  mapped: () => mapped(0),
  text: () => String(text(0)),
  json: () => JSON.stringify(json(0)),
  guarded: () => guarded(0),
  iterated: () => [...new Walk()]
})) {
  try {
    start();
  } catch (error) {
    console.log(name, error instanceof RangeError);
  }
}
console.log("end");
