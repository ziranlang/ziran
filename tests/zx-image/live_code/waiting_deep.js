// Calls that wait far down, in every kind of block, and in many tasks at once.
const later = async (value) => {
  await null;
  return value;
};
class Sum {
  #total = 0;
  async add(...values) {
    try {
      this.#total += await later(values.length);
      for (const value of values) {
        try {
          if (value === 2) {
            throw { value };
          }
          await value;
        } catch ({ value: caught }) {
          await null;
          this.#total += caught;
        } finally {
          await later();
        }
      }
      return this.#total;
    } finally {
      this.#total = 0;
    }
  }
}
async function* down(n) {
  if (n) {
    yield n;
    yield* down(n - 1);
  }
}
const order = [];
async function deep(n) {
  order.push(n);
  if (!n) {
    await null;
    return 0;
  }
  const below = await deep(n - 1);
  order.push(-n);
  return 1 + below;
}
async function fails(n) {
  if (!n) {
    throw new Error("deep");
  }
  try {
    await fails(n - 1);
  } finally {
    order.push("left");
  }
}
async function pairs(n) {
  if (!n) {
    return 1;
  }
  const [a, b] = await Promise.all([pairs(n - 1), pairs(n - 1)]);
  return a + b;
}
let calls = 0;
async function endless() {
  calls++;
  await endless();
}
async function choose(value) {
  switch (await value) {
    case 1:
      return "one";
    default:
      for (;;) {
        if (await later(true)) {
          return "other";
        }
      }
  }
}
async function main() {
  const sum = new Sum();
  console.log(await sum.add(1, 2, 3), await sum.add());
  let seen = "";
  for await (const n of down(60)) {
    seen += n % 10;
  }
  console.log(seen);
  console.log(await deep(1500), order.length, order.slice(-3).join());
  order.length = 0;
  try {
    await fails(1200);
  } catch (error) {
    console.log(error.message, order.length);
  }
  console.log(await pairs(8), await choose(1), await choose(2));
  try {
    await endless();
  } catch (error) {
    console.log(error.name, calls > 400);
  }
  const all = [];
  for (let i = 0; i < 200; i++) {
    all.push(
      (async () => {
        const many = Array.from({ length: 30 }, (_, k) => ({ text: "t" + k }));
        await later();
        await i;
        return many[i % 30].text;
      })()
    );
  }
  console.log((await Promise.all(all)).slice(28, 32).join());
  let total = 0;
  for (let i = 0; i < 3000; i++) {
    total += await i;
  }
  console.log(total);
}
await main();
