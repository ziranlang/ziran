// Map, Set and the weak classes: filling them from every kind of source, replaced
// methods, borrowed methods and the shape of their prototypes.
const show = (f) => {
  try {
    console.log(f());
  } catch (e) {
    console.log(e instanceof TypeError ? "TypeError" : String(e));
  }
};
const names = (o) =>
  Object.getOwnPropertyNames(o)
    .filter((n) => !/^getOrInsert/.test(n))
    .sort()
    .join();
const text = (m) => [...m].map((x) => String(x)).join("|") + "#" + m.size;
show(() =>
  text(
    new Map([
      ["a", 1],
      ["b", 2],
      ["a", 3]
    ])
  )
);
show(() => text(new Set("hello")));
show(() => text(new Set([1, , 2, NaN, NaN, 0, -0])));
show(() => text(new Map(new Map([[1, 2]]))));
show(() => text(new Map([{ 0: "k", 1: "v" }])));
show(() => text(new Map([["only"]])));
show(() => text(new Map([1])));
show(() => new Map(5));
show(() => new Set({}));
show(() => new WeakSet([1]));
show(() => {
  const o = {};
  return new WeakMap([[o, 5]]).get(o) + String(new WeakSet([o]).has(o));
});
show(() => {
  let closed = 0;
  const it = {
    [Symbol.iterator]() {
      return {
        next: () => ({ done: false, value: 1 }),
        return() {
          closed++;
          return {};
        }
      };
    }
  };
  try {
    new Map(it);
  } catch (e) {
    return closed + e.constructor.name;
  }
});
show(() => {
  let closed = 0;
  function* g() {
    try {
      yield [1, 2];
      yield { 0: 3, 1: 4 };
      yield 7;
    } finally {
      closed++;
    }
  }
  try {
    new Map(g());
  } catch (e) {
    return closed + e.constructor.name;
  }
});
class Doubling extends Set {
  add(v) {
    return super.add(v * 2);
  }
}
show(() => text(new Doubling([1, 2])));
class Plain extends Map {
  constructor(x) {
    super(x);
    this.tag = "t";
  }
}
show(() => {
  const p = new Plain([["x", 1]]);
  return text(p) + p.tag + p.get("x") + (p instanceof Map);
});
class Broken extends Map {
  get set() {
    return 5;
  }
}
show(() => new Broken([[1, 2]]));
show(() => new Broken().size);
const order = [];
class Watched extends Set {
  get add() {
    order.push("get add");
    return super.add;
  }
}
new Watched({
  [Symbol.iterator]() {
    order.push("open");
    return [1, 2][Symbol.iterator]();
  }
});
show(() => order.join());
show(() => {
  const m = new Map([[1, 2]]);
  const seen = [];
  m.forEach(
    function (v, k, t) {
      seen.push(v, k, t === m, this.x);
    },
    { x: 9 }
  );
  return seen.join();
});
show(() => {
  const s = new Set([1, 2, 3]);
  const seen = [];
  s.forEach((v, k) => {
    seen.push(v, k);
    if (v < 3) s.delete(v + 1);
    if (v === 1) s.add(9);
  });
  return seen.join();
});
show(() => new Set([1]).forEach());
show(() => names(Map.prototype));
show(() => names(Set.prototype));
show(() => [WeakMap, WeakSet, WeakRef, FinalizationRegistry].map((c) => names(c.prototype)).join("; "));
show(() =>
  [
    Set.prototype.keys === Set.prototype.values,
    Set.prototype[Symbol.iterator] === Set.prototype.values,
    Map.prototype[Symbol.iterator] === Map.prototype.entries,
    Set.prototype.keys.name,
    Map.prototype.keys.name,
    Map.prototype.set.length,
    Map.prototype.get.name
  ].join()
);
show(() => {
  const d = Object.getOwnPropertyDescriptor(Map.prototype, "size");
  return [d.get.name, d.set, d.enumerable, d.configurable, d.get.call(new Map([[1, 1]]))].join();
});
show(() => Object.getOwnPropertyDescriptor(Map.prototype, "size").get.call(new Set()));
show(() => Map.prototype.get.call(new Set(), 1));
show(() => Set.prototype.has.call({}, 1));
show(() => Set.prototype.add.call(undefined, 1));
show(() => new Map().size());
show(() => {
  const m = new Map([["a", 1]]);
  m.get = () => "own";
  return m.get("a") + m.has("a");
});
show(() => {
  const m = new Map([
    ["k", 1],
    ["l", 2]
  ]);
  return [
    [...m.keys()].join(),
    [...m.values()].join(),
    [...m.entries()].join(";"),
    m.delete("k"),
    m.delete("k"),
    m.has("k"),
    m.set("z", 1) === m,
    m.clear(),
    m.size
  ].join();
});
for (const name of ["get", "has", "size", "keys"])
  show(() => {
    const m = new Map([["a", 1]]);
    const v = m[name];
    return typeof v === "function" ? String(v.call(m, "a")) : v;
  });
show(() => {
  const r = new WeakRef({ a: 1 });
  return r.deref().a;
});
show(() => {
  const r = new FinalizationRegistry(() => 0),
    k = {};
  return [r.register(k, 1, k), r.unregister(k), r.unregister(k)].join();
});
show(() => new WeakRef(1));
const saved = Map.prototype.set;
Map.prototype.set = function (k, v) {
  return saved.call(this, k, v + "!");
};
show(() => text(new Map([["a", 1]])));
Map.prototype.set = saved;
show(() => text(new Map([["a", 1]])));
show(() => {
  const M = Map;
  return text(new M([{ 0: 1, 1: 2 }]));
});
show(() => text(Reflect.construct(Set, [[1, 2]], Doubling)));
