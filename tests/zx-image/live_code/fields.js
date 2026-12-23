// Fields and elements that a short way must not read or write by itself.
const out = [];
const times = (n, run) => {
  let last;
  for (let i = 0; i < n; i++) last = run(i);
  return last;
};

// One place sees records of several forms, and a missing field.
function total(records) {
  let sum = 0;
  for (let i = 0; i < records.length; i++) sum += records[i].x ?? 1000;
  return sum;
}
const forms = [
  { x: 1 },
  { y: 2, x: 3 },
  { y: 1, z: 2, x: 5 },
  { y: 1 },
  JSON.parse('{"x":7}')
];
out.push(times(20, () => total(forms)));

// Accessors, inherited fields and setters.
class Base {
  get x() {
    return this.reads++;
  }
  set x(value) {
    this.writes = value;
  }
}
class Child extends Base {
  constructor() {
    super();
    this.reads = 0;
    this.writes = 0;
  }
}
const child = new Child();
const plain = { x: 1, reads: 0, writes: 0 };
function touch(record, value) {
  record.x = value;
  return record.x + record.writes;
}
out.push(
  times(20, (i) => touch(i % 3 ? plain : child, i)),
  child.reads,
  child.writes,
  plain.x
);

// A field that becomes an accessor, is deleted, frozen or gets another parent.
function read(record) {
  return record.a;
}
function write(record, value) {
  "use strict";
  record.a = value;
}
const changing = { a: 1, b: 2 };
out.push(times(20, () => read(changing)));
Object.defineProperty(changing, "a", { get: () => "computed", configurable: true });
out.push(read(changing));
delete changing.a;
out.push(read(changing), read(Object.create({ a: "parent" })));
Object.setPrototypeOf(changing, { a: "late" });
out.push(read(changing));
const cold = { a: 1 };
times(20, (i) => write(cold, i));
Object.freeze(cold);
try {
  write(cold, 99);
  out.push("written");
} catch (error) {
  out.push(error.constructor.name);
}
out.push(cold.a);
for (const nothing of [null, undefined]) {
  try {
    read(nothing);
  } catch (error) {
    out.push(error instanceof TypeError);
  }
}
out.push(read(5), read("text"), read([1]), read(Object.assign([1], { a: "on array" })));

// A key that means the parent, and one that is only spelled like it.
function parent(record) {
  return record.__proto__;
}
out.push(times(20, () => parent({ a: 1 }) === Object.prototype));
out.push(times(20, () => parent(JSON.parse('{"__proto__":4}'))));
const swapped = { b: 1 };
swapped.__proto__ = { a: "from parent" };
out.push(read(swapped), Object.keys(swapped).join());

// More fields than a short search looks at.
const many = {};
for (let i = 0; i < 40; i++) many["k" + i] = i;
many.a = "last";
out.push(times(20, () => read(many)));

// Lengths, and keys that are no index.
function size(value) {
  return value.length;
}
const holes = [1, , 3];
for (let i = 0; i < 12; i++)
  out.push(
    size([holes, "text", { length: "own" }, (a, b) => a, new Uint8Array(3), {}][i % 6])
  );
function at(list, key) {
  return list[key];
}
function numbered(list, start) {
  const found = [];
  for (let i = start; i < start + 5; i++) found.push(list[i]);
  return found.join();
}
Array.prototype[1] = "hole";
out.push(
  numbered(holes, -1),
  numbered("abc", -1),
  numbered({ 1: "one", "-1": "below" }, -1)
);
delete Array.prototype[1];
out.push(
  numbered(holes, -1),
  numbered(holes, 0.5),
  at(holes, -0),
  at(holes, NaN),
  at(holes, 1e10)
);
function fill(list, from) {
  for (let i = from; i < from + 4; i++) list[i] = i * 2;
  return list.length;
}
const grown = [0, 0];
out.push(
  fill(grown, 0),
  fill(grown, 6),
  fill(grown, 0.5),
  grown.join("|"),
  grown[1.5],
  at(grown, "2")
);
const guarded = Object.freeze([1, 2]);
try {
  fill(guarded, 0);
} catch (error) {
  out.push(error.constructor.name, guarded.join());
}
const proxy = new Proxy(
  { a: 1 },
  { get: (target, key) => String(key) + "!", set: () => true }
);
out.push(
  times(20, () => read(proxy)),
  (write(proxy, 3), read(proxy))
);

// Locals and parameters that change their kind of value.
function kinds(value, n) {
  let kept = 0;
  const seen = [];
  for (let i = 0; i < n; i++) {
    seen.push(typeof kept, typeof value);
    kept = i % 2 ? kept + 0.5 : kept > 2 ? "text" : kept + 1;
    if (typeof kept === "string") kept = i > 6 ? true : -0;
    value = i === 3 ? "changed" : i;
  }
  return [kept, Object.is(kept, -0), value, seen.join(""), arguments[0]].join();
}
out.push(kinds(1, 5), kinds(1, 6), kinds("x", 9), kinds(1.5, 20));
function counters(n) {
  let i = 0;
  const step = () => (i += 2);
  let sum = 0;
  while (i < n) {
    sum += i;
    step();
  }
  return sum;
}
out.push(counters(50));
// Constant texts written where another value was before.
function texts(n) {
  const record = { text: 1 };
  const list = [1, 2];
  for (let i = 0; i < n; i++) {
    const other = 7 + i;
    record.text = "constant";
    list[i & 1] = "element";
    record.other = other;
  }
  return [record.text, record.other, ...list].join();
}
out.push(texts(9));
console.log(out.map((value) => String(value)).join("\n"));
