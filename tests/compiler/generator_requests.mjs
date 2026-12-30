// An async generator answers its requests in order, also those its own body makes.
const log = [];
let own;
async function* asks() {
  own.next().then((step) => log.push("own " + step.value));
  log.push("body");
  yield 1;
  yield 2;
}
own = asks();
await own.next().then((step) => log.push("first " + step.value));
await own.next().then((step) => log.push("last " + step.done));
console.log(log.join(", "));

async function* counts(n) {
  try {
    for (let i = 0; i < n; i++) {
      const sent = yield i;
      if (sent) console.log("got", sent);
    }
  } finally {
    await null;
    console.log("closed");
  }
  return "end";
}
const queue = counts(2);
const steps = await Promise.all([
  queue.next(),
  queue.next("a"),
  queue.next("b"),
  queue.next()
]);
console.log(steps.map((step) => `${step.value} ${step.done}`).join(", "));
const left = counts(2);
await left.next();
console.log((await left.return(Promise.resolve(7))).value, (await left.next()).done);
console.log(await left.throw(new Error("late")).catch((error) => error.message));

// A value that rejects closes an ordinary iterator.
let closed = 0;
const rejects = {
  [Symbol.iterator]: () => ({
    next: () => ({ value: Promise.reject("no"), done: false }),
    return() {
      closed++;
      return {};
    }
  })
};
try {
  for await (const value of rejects) console.log(value);
} catch (error) {
  console.log(error, closed);
}

// Built-in constructors own their prototype, and errors read the message first.
for (const maker of [Boolean, Array, Map, TypeError]) {
  const own = Object.getOwnPropertyDescriptor(maker, "prototype");
  console.log(Object.getOwnPropertyNames(maker).slice(0, 3).join(), own.configurable);
}
const order = [];
new AggregateError(
  {
    *[Symbol.iterator]() {
      order.push("errors");
    }
  },
  {
    toString() {
      order.push("message");
      return "";
    }
  }
);
console.log(order.join());
