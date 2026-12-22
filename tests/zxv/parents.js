// The parents of whole kinds of values: which one a value has, when it is made
// and what a program can change about it. Node prints the same.
function show(name, run) {
  let text;
  try {
    text = String(run());
  } catch (error) {
    text = "throws " + error.name;
  }
  console.log(name + ": " + text);
}
const any = (value) => value;
const key = (name) => any(name);

// Names that nothing has, before any parent is asked for.
show("missing on record", () => any({ a: 1 })[key("nothing")]);
show("missing on array", () => any([1])[key("nothing")]);
show("missing on number", () => any(5)[key("nothing")]);
show("missing in record", () => key("nothing") in any({}));
show("inherited in record", () => key("toString") in any({}));
show("inherited in array", () => key("map") in any([]) && key("toString") in any([]));
show("own only", () => Object.hasOwn(any({}), key("toString")));
show("own keys", () => Object.keys(any({ b: 1, a: 2 })).join());

// Constructors and parents.
const values = [
  ["record", {}],
  ["array", []],
  ["function", () => 1],
  ["async", async () => 1],
  ["boolean", true],
  ["number", 1],
  ["string", "s"],
  ["bigint", 1n],
  ["symbol", Symbol("s")],
  ["promise", Promise.resolve(1)],
  ["map", new Map()],
  ["set", new Set()],
  ["weakmap", new WeakMap()],
  ["weakset", new WeakSet()],
  ["bytes", new Uint8Array(1)],
  ["floats", new Float64Array(1)],
  ["buffer", new ArrayBuffer(1)],
  ["view", new DataView(new ArrayBuffer(1))],
  ["error", new TypeError("t")]
];
for (const [name, value] of values) {
  show(name + " constructor", () => any(value)[key("constructor")].name);
  show(name + " parent", () => {
    const chain = [];
    for (
      let at = Object.getPrototypeOf(value);
      at !== null;
      at = Object.getPrototypeOf(at)
    ) {
      chain.push(at.constructor.name);
    }
    return chain.join(" > ");
  });
  show(
    name + " shares its parent",
    () => Object.getPrototypeOf(value) === value.constructor.prototype
  );
}

// Errors the engine throws itself.
const thrown = (run) => {
  try {
    run();
  } catch (error) {
    return error;
  }
};
show("thrown type error", () => {
  const e = thrown(() => any(null).x);
  return (
    e instanceof TypeError && Object.getPrototypeOf(e) === TypeError.prototype && e.name
  );
});
show("thrown range error", () => {
  const e = thrown(() => "a".repeat(any(-1)));
  return e instanceof RangeError && e.constructor.name;
});

// A program changes a parent: every value without its own sees it.
const before = any({ a: 1 });
Object.prototype.shared = "from Object";
Array.prototype.last = function () {
  return this[this.length - 1];
};
Number.prototype.twice = function () {
  return this * 2;
};
String.prototype.loud = function () {
  return this.toUpperCase() + "!";
};
Function.prototype.tag = "fn";
Boolean.prototype.not = function () {
  return !this.valueOf();
};
show("record made before", () => before.shared);
show("record made after", () => any({})[key("shared")]);
show("array through both", () =>
  [any([1, 2, 3]).last(), any([])[key("shared")]].join()
);
show("number", () => any(21).twice());
show("string", () => any("hey").loud());
show("function", () => any(() => 1).tag);
show("boolean", () => any(true).not());
show("listed through the parent", () => {
  const names = [];
  for (const name in any({ own: 1 })) names.push(name);
  return names.join();
});
delete Object.prototype.shared;
show("deleted again", () => any({})[key("shared")]);
delete Array.prototype.last;
delete Function.prototype.tag;

// Setters, getters and read-only fields on a parent.
Object.defineProperty(Object.prototype, "guard", {
  configurable: true,
  get() {
    return "got " + this.id;
  },
  set(value) {
    this.seen = value;
  }
});
show("getter sees the value", () => any({ id: 7 }).guard);
show("setter catches the write", () => {
  const o = any({});
  o.guard = 5;
  return Object.keys(o) + "=" + o.seen;
});
delete Object.prototype.guard;
Object.defineProperty(Object.prototype, "fixed", {
  configurable: true,
  value: 1,
  writable: false
});
show("read-only stops the write", () => {
  "use strict";
  const o = any({});
  o.fixed = 2;
  return o.fixed;
});
show("define passes it", () => {
  const o = any({});
  Object.defineProperty(o, "fixed", { value: 3 });
  return o.fixed;
});
delete Object.prototype.fixed;

// Values with a parent of their own.
const base = {
  hello() {
    return "hello " + this.name;
  }
};
const child = Object.create(base, { name: { value: "child" } });
show("own parent", () => child.hello() + " " + (key("toString") in child));
show("null parent", () => {
  const o = Object.create(null);
  o.a = 1;
  return [typeof o.toString, key("constructor") in o, Object.keys(o)].join();
});
show("changed parent", () => {
  const o = any({ name: "late" });
  Object.setPrototypeOf(o, base);
  return o.hello();
});
show("array with another parent", () => {
  const list = any([3, 1]);
  Object.setPrototypeOf(list, {
    size() {
      return this.length;
    }
  });
  return [list.size(), typeof list.map].join();
});
show("circle", () => {
  const a = any({}),
    b = Object.create(a);
  Object.setPrototypeOf(a, b);
});
show("literal __proto__", () => ({ __proto__: base, name: "lit" }).hello());
show("assigned __proto__", () => {
  const o = any({ name: "set" });
  o.__proto__ = base;
  return o.hello() + Object.keys(o);
});
show("computed __proto__", () => {
  const o = { ["__proto__"]: 5 };
  return Object.keys(o) + "=" + Object.getOwnPropertyDescriptor(o, "__proto__").value;
});
show(
  "read __proto__",
  () => any({}).__proto__ === Object.prototype && any([]).__proto__ === Array.prototype
);
show("fields named like the parent's", () => {
  const o = any({ constructor: 1, toString: 2, valueOf: 3 });
  return [o.constructor, o.toString, o.valueOf, Object.keys(o)].join();
});
show("write a name the parent has", () => {
  const o = any({});
  o.toString = () => "mine";
  return String(o) + Object.keys(o);
});

// The parent of parents, and symbols.
show("top", () => Object.getPrototypeOf(Object.prototype));
show("fixed top", () => {
  Object.setPrototypeOf(Object.prototype, {});
});
show("iterator", () => any([1, 2])[Symbol.iterator] === Array.prototype.values);
show("symbol on a parent", () => {
  const mark = Symbol("mark");
  Object.prototype[mark] = "seen";
  const r = any({})[mark] + any([])[mark];
  delete Object.prototype[mark];
  return r;
});
show("isPrototypeOf", () =>
  [
    Object.prototype.isPrototypeOf([]),
    Array.prototype.isPrototypeOf([]),
    Array.prototype.isPrototypeOf({})
  ].join()
);
