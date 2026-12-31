function update(value) {
  const previous = value++;
  const increased = value;
  const decreased = --value;
  return [
    String(previous),
    String(increased),
    String(decreased),
    typeof increased
  ].join("/");
}

let calls = 0;
for (const value of [2, 5n, " 7 ", null, -0, NaN, Infinity, 9007199254740993n]) {
  console.log(update(value));
  console.log(
    update({
      [Symbol.toPrimitive](hint) {
        if (hint !== "number") {
          throw new Error(hint);
        }
        calls++;
        return value;
      }
    })
  );
}
console.log(calls);
let writes = 0;
const marker = {};
const target = {
  get x() {
    return {
      valueOf() {
        throw marker;
      }
    };
  },
  set x(value) {
    writes++;
  }
};
try {
  target.x++;
} catch (error) {
  console.log(error === marker, writes);
}
let sum = 0;
const values = [];
for (let i = 0; i < 12000; i++) {
  values.push(i - 8000);
}
values.push(undefined, 4, 5);
for (const item of values) {
  if (item !== undefined) {
    sum += item % 13;
  }
}
console.log(sum);
let changes = 0;
for (let i = 0; i < 12000; i++) {
  const input =
    i === 11000
      ? {
          valueOf() {
            changes++;
            return 10;
          }
        }
      : i;
  if (typeof input === "number") {
    sum += Number(input);
  } else {
    sum -= Number(input);
  }
}
console.log(sum, changes);

function countTruthy(items) {
  let count = 0;
  for (const value of items) {
    if (value % 7) {
      count++;
    }
  }
  return count;
}

const numbers = [];
for (let i = 0; i < 12000; ++i) {
  numbers.push(i + 0.5);
}
numbers.push(NaN, Infinity, -Infinity, -0, 0, -14, 1, -1);
console.log(countTruthy(numbers));

async function suspendedUpdates() {
  const trace = [];
  let stored = 4n;
  const box = {
    get value() {
      trace.push("get");
      return stored;
    },
    set value(next) {
      trace.push("set");
      stored = next;
    }
  };
  async function operand(value) {
    trace.push("operand");
    await 0;
    if (value === marker) {
      throw marker;
    }
    return value;
  }
  const old = (await operand(box))[await operand("value")]++;
  console.log(String(old), String(stored), trace.join(","));
  trace.length = 0;
  try {
    box.value += await operand(marker);
  } catch (error) {
    console.log(error === marker, String(stored), trace.join(","));
  }
  trace.length = 0;
  try {
    ++box[await operand(marker)];
  } catch (error) {
    console.log(error === marker, String(stored), trace.join(","));
  }
}

suspendedUpdates();
