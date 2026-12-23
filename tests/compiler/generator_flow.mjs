// Every way out of a loop inside a generator. generator_flow.txt is what Node prints, except that
// a rejected value closes an ordinary iterator, as the current ECMAScript says.

// ---
const log = [];
function source(kind, items, extra = {}) {
  let i = 0;
  const it = {
    next() {
      log.push(kind + " next");
      const v = { value: items[i], done: i++ >= items.length };
      return kind === "async" ? Promise.resolve(v) : v;
    },
    return(v) {
      log.push(kind + " return");
      const r = extra.bad ? 5 : { value: v, done: true };
      return kind === "async" ? Promise.resolve(r) : r;
    }
  };
  return { [kind === "async" ? Symbol.asyncIterator : Symbol.iterator]: () => it };
}
async function* src() {
  try {
    yield { a: 1 };
    yield { a: 2, b: [3] };
  } finally {
    log.push("src done");
  }
}
const cases = {
  async *plain() {
    for await (const v of src()) yield v.a;
  },
  async *pattern() {
    for await (const { a, b: [c = 7] = [] } of src()) yield a + c;
  },
  async *existing() {
    let v;
    for await (v of src()) yield v.a;
    yield v.b[0];
  },
  async *early() {
    for await (const v of src()) {
      yield v.a;
      break;
    }
    yield "after";
  },
  async *nested() {
    for await (const v of src())
      for await (const w of [v.a, Promise.resolve(8)]) yield w;
  },
  async *sync() {
    for await (const v of source("sync", [Promise.resolve(1), 2])) yield v;
  },
  async *rejected() {
    for await (const v of source("sync", [Promise.reject(new Error("no")), 2])) yield v;
  },
  async *left() {
    for await (const v of source("async", [1, 2])) {
      yield v;
      break;
    }
  },
  async *leftSync() {
    for await (const v of source("sync", [1, 2])) {
      yield v;
      break;
    }
  },
  async *badReturn() {
    for await (const v of source("async", [1], { bad: true })) {
      yield v;
      break;
    }
  },
  async *threw() {
    for await (const v of source("async", [1], { bad: true })) {
      yield v;
      throw new Error("mine");
    }
  },
  async *returned() {
    for await (const v of source("async", [1, 2])) {
      yield v;
      return "r";
    }
  },
  async *labels() {
    outer: for await (const v of src()) {
      for (const w of [1, 2]) {
        yield v.a * w;
        continue outer;
      }
    }
  },
  async *notIterable() {
    for await (const v of 5) yield v;
  },
  async *caught() {
    try {
      for await (const v of source("async", [1])) {
        yield v;
        throw 1;
      }
    } catch (e) {
      yield "c" + e;
    } finally {
      yield "f";
    }
  },
  async *chain() {
    for await (const v of cases.pattern()) yield v;
    yield* cases.plain();
  },
  *syncThrew() {
    for (const v of source("sync", [1], { bad: true })) {
      yield v;
      throw new Error("mine");
    }
  },
  *syncLeft() {
    for (const v of source("sync", [1], { bad: true })) {
      yield v;
      break;
    }
  }
};
async function main() {
  for (const [name, make] of Object.entries(cases)) {
    const out = [];
    log.length = 0;
    try {
      for await (const v of make()) {
        out.push(v);
        if (out.length > 9) break;
      }
    } catch (e) {
      out.push(
        e.constructor.name +
          (e.message === "mine" || e.message === "no" ? e.message : "")
      );
    }
    console.log(name, out.join(), "|", log.join());
  }
  const g = cases.left();
  await g.next();
  log.length = 0;
  console.log(JSON.stringify(await g.return("x")), log.join());
}
main();

// ---
function* a() {
  for (const x of [1, 2, 3]) {
    try {
      yield x;
      if (x == 2) break;
      continue;
    } finally {
      console.log("fin", x);
    }
  }
  yield "end";
}
console.log([...a()].join());
function* b() {
  let i = 0;
  while (true) {
    try {
      i++;
      yield i;
      if (i < 3) continue;
      break;
    } finally {
      yield "f" + i;
    }
  }
}
console.log([...b()].join());

// ---
function* a(k) {
  switch (k) {
    case 1:
      yield "one";
    case 2:
      yield "two";
      break;
    default:
      yield "other";
  }
  yield "end";
}
console.log([...a(1)].join(), [...a(2)].join(), [...a(3)].join());

// ---
function* b() {
  for (const x of [1, 2, 3]) {
    switch (x) {
      case 2:
        continue;
      case 3:
        return "r";
    }
    yield x;
  }
}
console.log([...b()].join());

// ---
function* c() {
  block: {
    yield 1;
    if (Date.now() > 0) break block;
    yield 2;
  }
  yield 3;
}
console.log([...c()].join());

// ---
function* names(o) {
  for (const k in o) {
    yield k;
    if (o && typeof o === "object") delete o.c;
  }
}
class P {
  constructor() {
    this.own = 1;
  }
}
P.prototype.up = 2;
for (const o of [{ a: 1, b: 2, c: 3 }, "xy", null, undefined, 5, new P(), [7, 8]])
  console.log([...names(o)].join());
function* jumps() {
  let k;
  out: for (k in { a: 1, b: 2, c: 3 }) {
    for (const j in { x: 1, y: 2 }) {
      if (k === "b") continue out;
      if (k === "c") break out;
      yield k + j;
    }
  }
  yield k;
}
console.log([...jumps()].join());
function* plain() {
  for (const k in { a: 1, b: 2 }) {
    if (k === "a") continue;
    return k;
  }
}
console.log(plain().next().value);
function* src() {
  for (const k in yield "which") yield k;
}
const g = src();
g.next();
console.log(g.next({ q: 1 }).value);

// ---
const log = [];
function* labels() {
  outer: for (const x of [1, 2, 3]) {
    try {
      for (const y of [1, 2]) {
        try {
          if (x === 2) continue outer;
          yield x * 10 + y;
          if (x === 3) break outer;
        } finally {
          log.push("in" + x + y);
        }
      }
    } finally {
      log.push("out" + x);
    }
  }
  yield "end";
}
console.log([...labels()].join(), log.join());
function* sw(k) {
  switch (k) {
    default:
      yield "d";
    case yield "ask":
      yield "y";
      break;
    case 3: {
      const z = yield "three";
      return z;
    }
  }
  yield "after";
}
for (const k of [undefined, 3, 4]) {
  const g = sw(k),
    out = [];
  let r = g.next();
  while (!r.done) {
    out.push(r.value);
    r = g.next();
  }
  console.log(k, out.join(), r.value);
}
function* loopSwitch() {
  a: while (true) {
    for (let i = 0; ; i++) {
      switch (i) {
        case 0:
          continue;
        case 1:
          yield i;
          break;
        case 4:
          break a;
        default:
          try {
            yield -i;
            continue;
          } finally {
            yield "f";
          }
      }
      yield "s" + i;
    }
  }
}
console.log([...loopSwitch()].join());
function* ret() {
  for (const x of [1]) {
    switch (x) {
      case 1:
        return 5;
    }
  }
}
console.log(JSON.stringify(ret().next()));
async function* as() {
  x: for await (const v of [1, 2, 3]) {
    switch (v) {
      case 2:
        continue x;
    }
    try {
      yield v;
    } finally {
      if (v === 3) break x;
    }
  }
}
async function main() {
  for await (const v of as()) console.log(v);
}
main();
