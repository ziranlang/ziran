// structuredClone against Node: what is copied, what is dropped and what is refused.
const show = (name, run) => {
  let text;
  try {
    text = String(run());
  } catch (error) {
    text = "throws " + error.name + " " + error.code;
  }
  console.log(name + ": " + text);
};
const copy = (value) => structuredClone(value);
const own = (value) => Object.getOwnPropertyNames(value).join();
const tag = (value) => Object.prototype.toString.call(value);

show("numbers", () =>
  [Object.is(copy(-0), -0), copy(NaN), copy(1e300), copy(12n)].join()
);
show("nothing", () => [copy(undefined), copy(null), copy(true), copy("é😀")].join());
show("record", () => JSON.stringify(copy({ b: 1, a: [1, { c: null }], 2: "x" })));
show("order", () => Object.keys(copy({ b: 1, 3: 1, a: 1, 1: 1 })).join());
show("cycle", () => {
  const a = { list: [] };
  a.self = a;
  a.list.push(a, a.list);
  const b = copy(a);
  return [b !== a, b.self === b, b.list[0] === b, b.list[1] === b.list].join();
});
show("shared", () => {
  const inner = { n: 1 };
  const b = copy([inner, inner]);
  return [b[0] === b[1], b[0] !== inner].join();
});
show("holes", () => {
  const list = [1, , 3];
  list.length = 5;
  const b = copy(list);
  return [b.length, 1 in b, 2 in b, 4 in b].join();
});
show("array fields", () => {
  const list = [1];
  list.extra = "kept";
  return copy(list).extra;
});
show("class", () => {
  class Point {
    #secret = 1;
    x = 2;
    get y() {
      return 3;
    }
  }
  const b = copy(new Point());
  return [b.constructor === Object, own(b), b.y].join();
});
show("getter", () => {
  let calls = 0;
  const b = copy({
    get value() {
      return ++calls;
    }
  });
  return [b.value, b.value, calls].join();
});
show("getter throws", () =>
  copy({
    get value() {
      throw new RangeError("mine");
    }
  })
);
show("hidden", () => {
  const source = { a: 1, [Symbol("s")]: 2 };
  Object.defineProperty(source, "b", { value: 3 });
  const b = copy(source);
  return [own(b), Object.getOwnPropertySymbols(b).length].join();
});
show("frozen", () => Object.isFrozen(copy(Object.freeze({ a: 1 }))));
show("null parent", () => {
  const source = Object.create(null);
  source.a = 1;
  return Object.getPrototypeOf(copy(source)) === Object.prototype;
});
show("inherited", () => own(copy(Object.create({ a: 1 }))).length);
show("__proto__", () => {
  const b = copy(JSON.parse('{"__proto__": {"x": 1}}'));
  return [own(b), Object.getPrototypeOf(b) === Object.prototype].join();
});
show("boxed", () => {
  const b = copy([new Number(5), new String("ab"), new Boolean(false), Object(7n)]);
  return b.map((x) => typeof x + tag(x) + x.valueOf()).join();
});
show("date", () => {
  const b = copy(new Date(86400000));
  return [b instanceof Date, b.getTime(), isNaN(copy(new Date(NaN)))].join();
});
show("date fields", () => own(copy(Object.assign(new Date(1), { extra: 1 }))));
show("map", () => {
  const key = { k: 1 };
  const source = new Map([
    [key, key],
    ["n", new Map([[1, 2]])]
  ]);
  source.extra = 1;
  const b = copy(source);
  const [first] = b.keys();
  return [
    b instanceof Map,
    b.size,
    first !== key,
    b.get(first) === first,
    b.get("n").get(1),
    b.extra
  ].join();
});
show("set", () => {
  const b = copy(new Set([1, "a", { x: 1 }]));
  return [b instanceof Set, b.size, [...b][2].x].join();
});
show("error", () => {
  const source = new TypeError("bad", { cause: { why: 1 } });
  source.extra = 1;
  const b = copy(source);
  return [b instanceof TypeError, b.name, b.message, b.extra, tag(b)].join();
});
show("named error", () => {
  const source = new Error("bad");
  source.name = "Mine";
  const b = copy(source);
  return [b instanceof Error, b.name, b.message].join();
});
show("error subclass", () => {
  class Special extends RangeError {}
  const b = copy(new Special("deep"));
  return [b instanceof RangeError, b instanceof Special, b.name, b.message].join();
});
show("pattern", () => {
  const source = /a(b)/gi;
  source.lastIndex = 3;
  const b = copy(source);
  return [b instanceof RegExp, b.source, b.flags, b.lastIndex, b.test("xAB")].join();
});
show("bytes", () => {
  const whole = new Uint8Array([1, 2, 3, 4, 5, 6, 7, 8]);
  const b = copy([
    whole.subarray(2, 4),
    new Uint16Array(whole.buffer, 2, 2),
    new DataView(whole.buffer, 1, 3)
  ]);
  return [
    b[0].join("-"),
    b[0].byteOffset,
    b[0].buffer.byteLength,
    b[0].buffer === b[1].buffer,
    b[1].constructor.name,
    b[1].length,
    b[2].byteOffset,
    b[2].getUint8(0),
    b[0].buffer !== whole.buffer
  ].join();
});
show("buffer", () => {
  const source = new Uint8Array([7, 8]).buffer;
  const b = copy(source);
  return [b instanceof ArrayBuffer, b.byteLength, source.byteLength].join();
});
show("transfer", () => {
  const source = new Uint8Array([7, 8]);
  const b = structuredClone({ view: source }, { transfer: [source.buffer] });
  return [b.view.join("-"), source.byteLength, source.buffer.byteLength].join();
});
show("transfer twice", () => {
  const buffer = new ArrayBuffer(1);
  return structuredClone(1, { transfer: [buffer, buffer] });
});
show("transfer record", () => structuredClone(1, { transfer: [{}] }));
show("transfer detached", () => {
  const buffer = new ArrayBuffer(1);
  structuredClone(buffer, { transfer: [buffer] });
  return structuredClone(buffer);
});
show("failure keeps input", () => {
  const buffer = new ArrayBuffer(4);
  try {
    structuredClone([buffer, () => 1], { transfer: [buffer] });
  } catch {}
  return buffer.byteLength;
});
show("function", () => copy(() => 1));
show("method", () => copy({ run() {} }));
show("symbol", () => copy(Symbol("s")));
show("boxed symbol", () => copy(Object(Symbol("s"))));
show("weak map", () => copy(new WeakMap()));
show("weak set", () => copy(new WeakSet()));
show("weak ref", () => copy(new WeakRef({})));
show("promise", () => copy(Promise.resolve(1)));
show("generator", () => copy((function* () {})()));
show("proxy", () => copy(new Proxy({ a: 1 }, {})));
show("math", () => JSON.stringify(copy(Math)));
show("no value", () => {
  try {
    structuredClone();
  } catch (error) {
    return error.name;
  }
});
show("null options", () => structuredClone(1, null));
show("deep", () => {
  let root = null;
  for (let i = 0; i < 1000; i++) root = { next: root };
  let b = copy(root),
    n = 0;
  while (b) {
    b = b.next;
    n++;
  }
  return n;
});
show("name", () => [structuredClone.name, typeof globalThis.structuredClone].join());
show("error object", () => {
  try {
    copy(() => 1);
  } catch (e) {
    return [e instanceof Error, e.name, e.code, e.constructor.name].join();
  }
});
