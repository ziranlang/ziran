// What the methods of RegExp and String do with patterns, apart from the patterns
// themselves. js_regexp.py compares the output with Node.
const out = [];
const show = (name, f) => {
  let r;
  try {
    r = f();
  } catch (e) {
    r = "throws " + e.constructor.name;
  }
  out.push(
    name +
      ": " +
      (typeof r === "string"
        ? r
        : JSON.stringify(r, (k, v) => (v === undefined ? "undef" : v)))
  );
};
const full = (m) =>
  m && {
    a: [...m],
    i: m.index,
    g: m.groups === undefined ? "none" : { ...m.groups },
    d: m.indices ? [...m.indices] : 0,
    keys: Object.keys(m).join()
  };
show("exec", () => full(/(?<y>\d+)-(?<m>\d+)(x)?/d.exec("on 2024-05!")));
show("sticky", () => {
  const r = /a/y;
  return [r.test("ba"), r.lastIndex, ((r.lastIndex = 1), r.test("ba")), r.lastIndex];
});
show("global", () => {
  const r = /a./g,
    s = "abacad",
    o = [];
  let m;
  while ((m = r.exec(s))) {
    o.push(m[0], r.lastIndex);
  }
  return o.concat(r.lastIndex);
});
show("props", () => {
  const r = /a\/b/gimsuy;
  return [
    r.source,
    r.flags,
    r.global,
    r.ignoreCase,
    r.multiline,
    r.dotAll,
    r.unicode,
    r.sticky,
    r.unicodeSets,
    r.hasIndices,
    String(r)
  ];
});
show("empty source", () => [
  new RegExp("").source,
  new RegExp("/").source,
  new RegExp("\n").source,
  new RegExp("[/]").source
]);
show("replace", () => "aBc aBd".replace(/a(B)(?<x>.)/g, "[$1$<x>$&$$$`$'$3$01$10]"));
show("replace fn", () =>
  "a1b22".replace(/(\d)(\d)?/g, (...a) =>
    JSON.stringify(a.map((x) => (x === undefined ? "u" : x)))
  )
);
show("replace one", () => "aaa".replace(/a/, "b"));
show("replace empty", () => "abc".replace(/x*/g, "-"));
show("replaceAll", () => "a.a.a".replaceAll(/\./g, "!"));
show("replaceAll nog", () => "a.a".replaceAll(/\./, "!"));
show("split", () => [
  "a, b,c".split(/\s*,\s*/),
  "abc".split(/(?:)/),
  "a1b2c".split(/(\d)/),
  "a1b2c".split(/\d/, 2),
  "".split(/x/),
  "".split(/(?:)/),
  "test".split(/(?:)/, -1),
  "\u{1f600}x".split(/(?:)/u),
  "aXbxc".split(/x/i),
  "abc".split(/$/)
]);
show("match", () => [
  "abab".match(/b/g),
  "abab".match(/x/g),
  "ab".match(/(b)/)?.index,
  "a\u{1f600}".match(/(?:)/gu),
  "a\u{1f600}".match(/(?:)/g)
]);
show("matchAll", () =>
  [..."a1b2".matchAll(/([a-z])(\d)/g)].map((m) => [m[1], m[2], m.index])
);
show("matchAll nog", () => [..."a1".matchAll(/a/)]);
show("matchAll proto", () => {
  const it = "a".matchAll(/a/g);
  return [
    Object.prototype.toString.call(it),
    typeof it.next,
    it[Symbol.iterator]() === it
  ];
});
show("search", () => ["abc".search(/c/), "abc".search(/x/), "abc".search(/b/g)]);
show("lastIndex kept", () => {
  const r = /b/g;
  r.lastIndex = 7;
  "abc".search(r);
  return r.lastIndex;
});
show("ctor", () => {
  const r = /a/gi;
  const n = new RegExp(r),
    m = new RegExp(r, "m");
  return [
    n !== r,
    n.flags,
    m.flags,
    RegExp(r) === r,
    RegExp(r, "g") === r,
    RegExp("a").source,
    new RegExp(undefined).source,
    new RegExp(null).source
  ];
});
show("bad flags", () => new RegExp("a", "gg"));
show("bad flags2", () => new RegExp("a", "uv"));
show("bad pattern", () => new RegExp("("));
show("instance", () => [
  /a/ instanceof RegExp,
  Object.prototype.toString.call(/a/),
  typeof /a/,
  RegExp.prototype.toString.call({ source: "x", flags: "y" }),
  /a/.constructor === RegExp,
  RegExp.name,
  RegExp.length,
  Object.keys(/a/)
]);
show("proto getters", () => [
  RegExp.prototype.source,
  RegExp.prototype.flags,
  RegExp.prototype.global,
  String(RegExp.prototype)
]);
show("getter bad", () =>
  Object.getOwnPropertyDescriptor(RegExp.prototype, "global").get.call({})
);
show("getter name", () => [
  Object.getOwnPropertyDescriptor(RegExp.prototype, "global").get.name,
  RegExp.prototype[Symbol.replace].name,
  RegExp.prototype[Symbol.matchAll].length
]);
show("last index desc", () => Object.getOwnPropertyDescriptor(/a/, "lastIndex"));
show("species", () => RegExp[Symbol.species] === RegExp);
show("subclass", () => {
  class R extends RegExp {
    exec(s) {
      const m = super.exec(s);
      if (m) {
        m[0] += "!";
      }
      return m;
    }
  }
  const r = new R("a", "g");
  return [
    r instanceof R,
    r instanceof RegExp,
    r.test("a"),
    "xa".replace(new R("a"), "[$&]"),
    "bab".split(new R("a"))
  ];
});
show("own exec", () => {
  const r = /a/;
  r.exec = () => ({ index: 1, 0: "zz", length: 1 });
  return ["abcd".replace(r, "[$&]"), r.test("q"), "abcd".match(r)[0]];
});
show("exec bad", () => {
  const r = /a/;
  r.exec = () => 1;
  return r.test("a");
});
show("exec coerces", () => [full(/null/.exec(null)), /undefined/.test(), /1/.test(1)]);
show("frozen", () => {
  const r = Object.freeze(/a/g);
  return r.exec("a");
});
show("symbol tag", () => [
  typeof RegExp.prototype[Symbol.match],
  RegExp.prototype.hasOwnProperty("lastIndex")
]);
show("startsWith", () => "abc".startsWith(/a/));
show("includes", () => "abc".includes(/a/));
show("literal fresh", () => {
  const f = () => /a/g;
  const a = f();
  a.lastIndex = 3;
  return [f() !== a, f().lastIndex];
});
show("named order", () => Object.keys(/(?<b>x)(?<a>y)?/.exec("x").groups));
show("groups proto", () => Object.getPrototypeOf(/(?<b>x)/.exec("x").groups));
show("unicode idx", () => {
  const r = /\udf06/u;
  const q = /./gu;
  q.lastIndex = 1;
  const m = q.exec("\u{1d306}x");
  return [r.exec("\u{1d306}"), m && m[0].length, m && m.index, q.lastIndex];
});
show("stringify", () => JSON.stringify({ r: /a/ }));
show("spread", () => ({ .../a/ }));
show("string arg", () => [
  "a.c".match("."),
  "abc".search("c"),
  [..."aba".matchAll("a")].length,
  "a.b".split("."),
  "a.b".replace(".", "-")
]);
console.log(out.join("\n"));

{
  const log = (...a) => console.log(JSON.stringify(a));
  const t = "ab-12 cd-345 x";
  for (const p of [
    "$1",
    "$2$1",
    "[$&]",
    "<$`|$'>",
    "$$",
    "$",
    "$3",
    "$0",
    "$01",
    "$10",
    "$11",
    "$02x",
    "a$",
    "$<n>",
    "$<n",
    "$$1",
    "$1$1$1",
    "",
    "x$x$1"
  ]) {
    log(
      p,
      t.replace(/(\w+)-(\d+)/g, p),
      t.replace(/(\w+)-(\d+)/, p),
      t.replace(/(?<n>\w+)-(\d+)/g, p),
      t.replace(/(z)|-/g, p),
      t.replace(/x*/g, p),
      t.replaceAll(/(c)(d)/g, p),
      "aXbX".replace(/X/y, p),
      "éa😀b".replace(/(😀)/gu, p)
    );
  }
  log(
    t.replace(/(\w)(\w)?-/g, function (...a) {
      return JSON.stringify(a);
    })
  );
  log(t.replace(/(?<k>\d)\d/g, (...a) => JSON.stringify(a)));
  log(
    "aaa".replace(/a/g, () => undefined),
    "aaa".replace(/a/g, () => ({
      toString() {
        return "$1";
      }
    })),
    "abc".replace(/(b)|(z)/, (m, x, y, i, s) => [m, x, y, i, s].join())
  );
  const it = "a1b22".matchAll(/([a-z])(\d+)/g);
  log(
    [...it].map((m) => [m[0], m[1], m[2], m.index, m.input, m.length, Object.keys(m)])
  );
  log(
    [..."éa".matchAll(/x*/g)].length,
    [..."😀a".matchAll(/x*/gu)].map((m) => m.index),
    [..."😀a".matchAll(/x*/g)].map((m) => m.index)
  );
  const r = /a/g;
  r.lastIndex = 1;
  log(
    [..."aaa".matchAll(r)].map((m) => m.index),
    r.lastIndex
  );
  log(
    [..."aab".matchAll(/a/gy)].map((m) => m.index),
    [..."bab".matchAll(/(?<q>a)/dg)].map((m) => [m.groups.q, m.indices[0]])
  );
  const j = "x1y2z3".matchAll(/\d|(?=z)/g);
  const first = j.next().value;
  first[0] = "changed";
  first.length = 0;
  log(j.next().value[0], [...j].length, j.next());
  const old = RegExp.prototype.exec;
  const k = "p1q2r3s".matchAll(/\d/g);
  k.next();
  let calls = 0;
  RegExp.prototype.exec = function (s) {
    calls++;
    return old.call(this, s);
  };
  log(
    [...k].map((m) => m[0] + m.index),
    calls
  );
  RegExp.prototype.exec = old;
  const e = "ab".matchAll(/x*/g);
  e.next();
  RegExp.prototype.exec = function (s) {
    return old.call(this, s);
  };
  log([...e].map((m) => m.index));
  RegExp.prototype.exec = old;
  const s = /b/g;
  s.lastIndex = 5;
  log(
    "abcb".replace(s, "$&$&"),
    s.lastIndex,
    "abcb".match(s),
    s.lastIndex,
    "zz".match(s)
  );
  s.lastIndex = 7;
  log(s.test("ab"), s.lastIndex);
  const n = /b/;
  n.lastIndex = 7;
  log(
    n.test("ab"),
    n.lastIndex,
    "abcb".replace(n, "$&!"),
    "1,2".match(/\d/gu),
    "aab".match(/a/gy)
  );
}

// Patterns that the compiler knows from strings.
const joined = new RegExp("(a)" + "b?" + "\\d", "g");
console.log(
  joined.source,
  joined.flags,
  joined.lastIndex,
  "ab1a2".replace(joined, "<$1>")
);
console.log(new RegExp("x/y").source, new RegExp("").source, new RegExp("\n").source);
for (const text of ["q", "1"]) {
  const fresh = new RegExp("\\d");
  fresh.count = (fresh.count ?? 0) + 1;
  console.log(fresh.test(text), fresh.count);
}
