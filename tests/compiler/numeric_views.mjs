// Numeric arrays and their buffers as the standard has them.
const t = (n, f) => {
  let r;
  try {
    r = f();
    r = typeof r === "string" ? r : (JSON.stringify(r) ?? String(r));
  } catch (e) {
    r = e.name + (e.message === "mine" ? " of the program" : "");
  }
  console.log(n, r);
};
const rab = (n) => new Uint8Array(new ArrayBuffer(n, { maxByteLength: 8 }));
Uint8Array.prototype["-1"] = "p";
Uint8Array.prototype["1.5"] = "q";
Uint8Array.prototype[9] = "z";
Uint8Array.prototype["-0"] = "m";
const a = new Uint8Array(2);
t("get", () => [a["-1"], a["1.5"], a[9], a["-0"], a["1e3"]].map(String).join());
t("has", () =>
  [Reflect.has(a, "-1"), "1.5" in a, 9 in a, "-0" in a, 1 in a, "x" in a].join()
);
t("rhas", () =>
  [Reflect.get(a, "-1"), Reflect.get(a, 9), Reflect.get(a, "1.5")].map(String).join()
);
const o = Object.create(a);
t("inherit", () =>
  [o["-1"], o[9], "9" in o, Reflect.has(o, "-1"), o[0]].map(String).join()
);
delete Uint8Array.prototype["-1"];
delete Uint8Array.prototype["1.5"];
delete Uint8Array.prototype[9];
delete Uint8Array.prototype["-0"];
for (const m of [
  "every",
  "some",
  "forEach",
  "map",
  "filter",
  "find",
  "findIndex",
  "findLast",
  "reduce",
  "reduceRight"
])
  t("shrink " + m, () => {
    const v = rab(4),
      s = [];
    v[m]((...x) => {
      const i = x.length === 4 ? x[2] : x[1];
      s.push(x.length === 4 ? x[1] : x[0]);
      if (s.length === 1) v.buffer.resize(2);
      return m === "every";
    }, 0);
    return s.map(String).join();
  });
for (const m of ["keys", "values", "entries"])
  t("iter " + m, () => {
    const b = new ArrayBuffer(4, { maxByteLength: 8 }),
      v = new Uint8Array(b, 0, 4),
      i = v[m]();
    i.next();
    b.resize(2);
    return i.next();
  });
t("oob keys", () => {
  const b = new ArrayBuffer(4, { maxByteLength: 8 }),
    v = new Uint8Array(b, 0, 4);
  b.resize(2);
  return v.keys();
});
for (const m of [
  "at",
  "includes",
  "join",
  "sort",
  "toReversed",
  "toSorted",
  "forEach",
  "fill"
])
  t("oob " + m, () => {
    const b = new ArrayBuffer(4, { maxByteLength: 8 }),
      v = new Uint8Array(b, 0, 4);
    b.resize(2);
    return String(v[m](() => 0));
  });
t("call", () => Uint8Array(2));
t("call0", () => Uint8Array());
t("callb", () => ArrayBuffer(2));
t("isView", () =>
  [
    ArrayBuffer.isView.name,
    ArrayBuffer.isView.length,
    Object.getOwnPropertyNames(ArrayBuffer).sort().join("/")
  ].join()
);
const iv = ArrayBuffer.isView;
t("isView fn", () => iv(a));
t("subname", () => {
  const c = Object.create(null);
  const v = new Uint8Array([1, 2, 3]);
  v.constructor = { [Symbol.species]: Uint16Array };
  return v.subarray(1).constructor === Uint16Array;
});
t("sub", () => {
  const v = new Uint8Array([1, 2, 3, 4]);
  let n;
  v.constructor = {};
  v.constructor[Symbol.species] = function (...x) {
    n = x.length;
    return new Uint8Array(...x);
  };
  return [n, v.subarray(1, 3)[0], n].map(String).join();
});
t("sub get", () => {
  const v = new Uint8Array([1, 2, 3, 4]);
  let n = 0;
  Object.defineProperty(v, "constructor", {
    get() {
      n++;
    }
  });
  return [v.subarray(1).length, n].join();
});
t("sub range", () => {
  const b = new ArrayBuffer(4, { maxByteLength: 8 }),
    v = new Uint8Array(b, 2);
  return v.subarray(
    {
      valueOf() {
        b.resize(1);
        return 1;
      }
    },
    2
  ).length;
});
t("arr sub", () => {
  class S extends Uint8Array {}
  const s = new S([1, 2, 3]).subarray(1);
  return s instanceof S;
});
t("sort detach", () => {
  const v = new Uint8Array(4);
  let n = 0;
  v.sort(() => {
    n++;
    if (n === 1) structuredClone(v.buffer, { transfer: [v.buffer] });
    return 0;
  });
  return v.length;
});
t("from iter", () => {
  const s = [
    1,
    2,
    {
      valueOf() {
        s.length = 3;
        return 3;
      }
    },
    4
  ];
  return Array.from(new Uint8Array(s)).join();
});
t("tostr", () => Uint8Array.prototype.toString === Array.prototype.toString);
t("delete", () =>
  [
    Reflect.deleteProperty(a, "0"),
    Reflect.deleteProperty(a, "7"),
    Reflect.deleteProperty(a, "-1"),
    delete a.q
  ].join()
);
t("from this", () =>
  Array.from(
    Uint8Array.from([1, 2], function (x) {
      return this === undefined ? x : 9;
    })
  ).join()
);
t("concat", () => [].concat(new Uint8Array(2)).length);

const poison = () => {
  const a = [1, 2];
  Object.defineProperty(a, "constructor", {
    get() {
      throw new Error("mine");
    }
  });
  return a;
};
t("concat", () => poison().concat());
t("filter", () => poison().filter(() => 1));
t("slice", () => poison().slice());
t("splice", () => poison().splice(0));
t("map", () => poison().map(() => 1));
t("flat", () => poison().flat());
t("json", () => {
  const o = JSON;
  o[0] = "a";
  o.length = 1;
  return Array.prototype.filter.call(o, () => true).join();
});
t("err", () => {
  const o = new Error();
  o[0] = "a";
  o.length = 1;
  return Array.prototype.filter.call(o, () => true).join();
});
t("args", () => {
  const o = (function () {
    return arguments;
  })("a", "b");
  return Array.prototype.filter.call(o, () => true).join();
});
t("sort num", () => {
  const v = new Float64Array([4, 3, 2]);
  let c = 0;
  v.sort((a, b) => ({
    [Symbol.toPrimitive]() {
      c++;
      if (c === 1) structuredClone(v.buffer, { transfer: [v.buffer] });
      return a - b;
    }
  }));
  return v.length;
});
t("arr sort num", () =>
  [3, 1, 2].sort((a, b) => ({
    valueOf() {
      return a - b;
    }
  }))
);
t("this fn", () => {
  const f = Int8Array;
  return new f(new Uint8Array([1, 2]))[1];
});
t("bigview to num", () => new Int8Array(new BigInt64Array(1)));

const args = (function () {
  return arguments;
})("a", "b");
t("tag", () => Object.prototype.toString.call(args));
t("tag2", () => {
  const f = Object.prototype.toString;
  return f.call(args) + f.apply(args) + Reflect.apply(f, args, []);
});
t("tag cb", () =>
  Array.prototype.map.call(args, (v, i, o) => Object.prototype.toString.call(o)).join()
);
t("arr", () =>
  [
    Array.isArray(args),
    args instanceof Array,
    args.constructor === Object,
    typeof args.map,
    args.length
  ].join()
);
class My {}
for (const v of [[], [1]])
  for (const E of [Error, My, Object])
    t("poison " + v.length + E.name, () => {
      const a = v.slice();
      Object.defineProperty(a, "constructor", {
        get() {
          throw new E("x");
        }
      });
      try {
        a.filter(() => 1);
      } catch (e) {
        return e instanceof E;
      }
    });
