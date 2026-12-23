console.log(
  new WeakRef({ a: 1 }),
  Object.create(Object.create(null)),
  [class {}],
  Object.assign(() => {}, { a: 1 }),
  Promise.reject(1).catch(() => {}) && 0,
  Array(150).fill(1n),
  new Uint8Array(120)
);
console.log(
  [1.5, , 3],
  Object.assign([], { a: 1 }),
  [[], {}],
  new Map(),
  new Set(),
  new Uint8Array(0),
  { a: { b: { c: {} } } },
  { a: { b: { c: new Map([[1, 1]]) } } },
  { a: { b: { c: new Date(0) } } }
);
const c = { n: 1 };
c.self = c;
c.list = [c];
console.log(c);
class N {
  constructor() {
    this.me = this;
  }
}
console.log(new N());
console.log(
  {
    toString() {
      return "x";
    },
    get a() {
      return 1;
    },
    set b(v) {},
    get c() {
      return 1;
    },
    set c(v) {}
  },
  new Error("m").message
);
console.log(
  {
    [Symbol.for("nodejs.util.inspect.custom")](d, o) {
      return `D${d}`;
    }
  },
  [
    {
      [Symbol.for("nodejs.util.inspect.custom")]() {
        return { z: 1 };
      }
    }
  ]
);
class Foo extends Map {
  constructor() {
    super([["a", { b: 1 }]]);
    this.size2 = 3;
  }
}
console.log(new Foo(), Object.assign(new Set([1]), { q: [1, 2] }));
console.log("%o", [1, { a: 2 }]);
console.log("%s %s %O", { a: 1 }, new (class Z {})(), { a: { b: { c: { d: 1 } } } });
const ag = new AggregateError([new RangeError("r")], "many");
ag.stack = "AggregateError: many";
ag.errors[0].stack = "RangeError: r";
console.log(ag);
console.log(
  Array.from({ length: 30 }, (_, i) => "item" + i),
  Object.setPrototypeOf({ a: 1 }, null),
  Object.setPrototypeOf([1], null),
  P1()
);
function P1() {
  return Object(5n);
}
console.log(
  String.prototype === undefined,
  new String("abc"),
  Object.assign(new Number(3), { a: 1 }),
  [undefined, null],
  [new P2(1)],
  async function* q() {}
);
function P2(a) {
  this.a = a;
}
