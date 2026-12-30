// WebAssembly: every numeric operation, every access to memory, tables, calls and references.
const out = [];
const leb = (n) => {
  const b = [];
  n >>>= 0;
  do {
    let c = n & 127;
    n >>>= 7;
    if (n) c |= 128;
    b.push(c);
  } while (n);
  return b;
};
const sleb = (v) => {
  let n = BigInt(v);
  const b = [];
  for (;;) {
    const c = Number(n & 127n);
    n >>= 7n;
    if ((n === 0n && !(c & 64)) || (n === -1n && c & 64)) {
      b.push(c);
      return b;
    }
    b.push(c | 128);
  }
};
const vec = (a) => [...leb(a.length), ...a.flat()];
const sec = (id, body) => [id, ...leb(body.length), ...body];
const T = { i: 0x7f, l: 0x7e, f: 0x7d, d: 0x7c, x: 0x6f, r: 0x70 };
const str = (s) => vec([...new TextEncoder().encode(s)]);
// funcs: [params, results, locals [[n,t]], body bytes]
function mod(
  funcs,
  {
    mem,
    imports = [],
    tables = [],
    globals = [],
    elems = [],
    datas = [],
    start,
    count
  } = {}
) {
  const types = [...imports.map((i) => [i[2], i[3]]), ...funcs];
  return new Uint8Array([
    0,
    97,
    115,
    109,
    1,
    0,
    0,
    0,
    ...sec(
      1,
      vec(
        types.map(([p, r]) => [
          0x60,
          ...vec([...p].map((c) => [T[c]])),
          ...vec([...r].map((c) => [T[c]]))
        ])
      )
    ),
    ...(imports.length
      ? sec(2, vec(imports.map(([m, n], k) => [...str(m), ...str(n), 0, ...leb(k)])))
      : []),
    ...sec(3, vec(funcs.map((_, k) => leb(k + imports.length)))),
    ...(tables.length ? sec(4, vec(tables)) : []),
    ...(mem ? sec(5, vec([[1, ...leb(mem[0]), ...leb(mem[1])]])) : []),
    ...(globals.length ? sec(6, vec(globals)) : []),
    ...sec(
      7,
      vec([
        ...funcs.map((_, k) => [...str("f" + k), 0, ...leb(k + imports.length)]),
        ...(mem ? [[...str("m"), 2, 0]] : []),
        ...tables.map((_, k) => [...str("t" + k), 1, k]),
        ...globals.map((_, k) => [...str("g" + k), 3, k])
      ])
    ),
    ...(start !== undefined ? sec(8, leb(start)) : []),
    ...(elems.length ? sec(9, vec(elems)) : []),
    ...(count !== undefined ? sec(12, leb(count)) : []),
    ...sec(
      10,
      vec(
        funcs.map(([, , l = [], b]) => {
          const c = [...vec(l.map(([n, t]) => [...leb(n), T[t]])), ...b, 0x0b];
          return [...leb(c.length), ...c];
        })
      )
    ),
    ...(datas.length ? sec(11, vec(datas)) : [])
  ]);
}
const V = {
  i: [0, 1, -1, 2, 7, 31, 32, 33, -2147483648, 2147483647, 65535, -129, 0x1234567],
  l: [
    0n,
    1n,
    -1n,
    63n,
    64n,
    -(1n << 63n),
    (1n << 63n) - 1n,
    0x123456789abcdefn,
    -300n,
    4294967296n
  ],
  f: [
    0,
    -0,
    1,
    -1,
    0.5,
    1.5,
    2.5,
    -2.5,
    -0.4,
    NaN,
    Infinity,
    -Infinity,
    2147483648,
    -2147483904,
    4294967296,
    9223372036854775808,
    1e-40,
    3.4e38,
    16777217
  ],
  d: [
    0,
    -0,
    1,
    -1,
    0.5,
    1.5,
    2.5,
    -3.5,
    -0.4,
    NaN,
    Infinity,
    -Infinity,
    2147483647.9,
    -2147483648.9,
    -2147483649,
    4294967295.5,
    4294967296,
    1.8446744073709552e19,
    9.2233720368547748e18,
    -9.223372036854775808e18,
    1e-310,
    1e300
  ]
};
const sig = (op) => {
  const R = [
    [0x45, "i:i"],
    [0x4f, "ii:i"],
    [0x50, "l:i"],
    [0x5a, "ll:i"],
    [0x60, "ff:i"],
    [0x66, "dd:i"],
    [0x69, "i:i"],
    [0x78, "ii:i"],
    [0x7b, "l:l"],
    [0x8a, "ll:l"],
    [0x91, "f:f"],
    [0x98, "ff:f"],
    [0x9f, "d:d"],
    [0xa6, "dd:d"],
    [0xa7, "l:i"],
    [0xa9, "f:i"],
    [0xab, "d:i"],
    [0xad, "i:l"],
    [0xaf, "f:l"],
    [0xb1, "d:l"],
    [0xb3, "i:f"],
    [0xb5, "l:f"],
    [0xb6, "d:f"],
    [0xb8, "i:d"],
    [0xba, "l:d"],
    [0xbb, "f:d"],
    [0xbc, "f:i"],
    [0xbd, "d:l"],
    [0xbe, "i:f"],
    [0xbf, "l:d"],
    [0xc1, "i:i"],
    [0xc4, "l:l"]
  ];
  return R.find(([k]) => op <= k)[1].split(":");
};
const show = (v) => (Object.is(v, -0) ? "-0" : String(v));
const run = (f, ...a) => {
  try {
    const v = f(...a);
    return Array.isArray(v) ? "[" + v.map(show) + "]" : show(v);
  } catch (e) {
    return (
      e.constructor.name +
      (e instanceof WebAssembly.RuntimeError ? ":" + e.message : "")
    );
  }
};
const inst = (b, i) => new WebAssembly.Instance(new WebAssembly.Module(b), i).exports;
const funcs = [],
  ops = [];
for (let op = 0x45; op <= 0xc4; op++) {
  const [p, r] = sig(op);
  ops.push([op.toString(16), p]);
  funcs.push([p, r, [], [...[...p].flatMap((_, k) => [0x20, k]), op]]);
}
for (let k = 0; k < 8; k++) {
  const p = "ffddffdd"[k],
    r = k < 4 ? "i" : "l";
  ops.push(["fc" + k, p]);
  funcs.push([p, r, [], [0x20, 0, 0xfc, k]]);
}
{
  const e = inst(mod(funcs));
  ops.forEach(([n, p], k) => {
    const f = e["f" + k];
    const row = [];
    for (const a of V[p[0]])
      if (p.length > 1) for (const b of V[p[1]]) row.push(run(f, a, b));
      else row.push(run(f, a));
    out.push(n + " " + row.join());
  });
}
// memory
{
  const L = "ilfdiiiillllll",
    S = "ilfdiilll",
    fs = [];
  [...L].forEach((t, k) => fs.push(["i", t, [], [0x20, 0, 0x28 + k, 0, ...leb(3)]]));
  [...S].forEach((t, k) =>
    fs.push(["i" + t, "", [], [0x20, 0, 0x20, 1, 0x36 + k, 0, ...leb(1)]])
  );
  fs.push(
    ["", "i", [], [0x3f, 0]],
    ["i", "i", [], [0x20, 0, 0x40, 0]],
    ["iii", "", [], [0x20, 0, 0x20, 1, 0x20, 2, 0xfc, 10, 0, 0]],
    ["iii", "", [], [0x20, 0, 0x20, 1, 0x20, 2, 0xfc, 11, 0]],
    ["iii", "", [], [0x20, 0, 0x20, 1, 0x20, 2, 0xfc, 8, 1, 0]],
    ["", "", [], [0xfc, 9, 1]]
  );
  const e = inst(
    mod(fs, {
      mem: [1, 3],
      datas: [
        [
          0,
          0x41,
          ...sleb(8),
          0x0b,
          ...vec([1, 2, 3, 0xff, 0x80, 0x90, 200, 150, 130, 7, 9])
        ],
        [1, ...vec([9, 8, 7, 6])]
      ],
      count: 2
    })
  );
  const first = e.m.buffer;
  const u = () => [...new Uint8Array(e.m.buffer, 0, 32)].join(" ");
  for (const at of [0, 5, 8, -1, 65530, 65536])
    out.push(at + " " + [...L].map((_, k) => run(e["f" + k], at)).join());
  [...S].forEach((t, k) => {
    for (const v of V[t].slice(-3)) {
      run(e["f" + (14 + k)], (4 * k) % 20, v);
    }
    out.push(run(e["f" + (14 + k)], 65533, V[t][1]));
    out.push(u());
  });
  out.push(
    run(e.f23),
    run(e.f24, 1),
    run(e.f23),
    first.byteLength,
    e.m.buffer.byteLength,
    run(e.f24, 2),
    run(e.f24, 1),
    run(e.f23),
    run(e.f0, 196600)
  );
  out.push(
    run(e.f25, 2, 0, 9),
    u(),
    run(e.f26, 30, 511, 2),
    u(),
    run(e.f27, 1, 1, 2),
    u(),
    run(e.f27, 1, 3, 2),
    run(e.f28),
    run(e.f27, 1, 0, 0),
    run(e.f27, 1, 0, 1),
    run(e.f25, 196600, 0, 9),
    run(e.f26, 196608, 0, 0),
    run(e.f26, 196609, 0, 0)
  );
}
// control: factorial loop, nested breaks, br_table, multi value, recursion, calls through a table, tail calls
{
  const log = [];
  const e = inst(
    mod(
      [
        [
          "l",
          "l",
          [[1, "l"]],
          [
            0x42, 1, 0x21, 1, 0x03, 0x40, 0x20, 1, 0x20, 0, 0x7e, 0x21, 1, 0x20, 0,
            0x42, 1, 0x7d, 0x22, 0, 0x50, 0x45, 0x0d, 0, 0x0b, 0x20, 1
          ]
        ],
        [
          "i",
          "i",
          [],
          [
            0x02,
            0x40,
            0x02,
            0x40,
            0x02,
            0x40,
            0x20,
            0,
            0x0e,
            2,
            0,
            1,
            2,
            0x0b,
            0x41,
            ...sleb(10),
            0x0f,
            0x0b,
            0x41,
            ...sleb(20),
            0x0f,
            0x0b,
            0x41,
            ...sleb(30)
          ]
        ],
        ["ii", "ii", [], [0x20, 1, 0x20, 0]],
        [
          "i",
          "i",
          [],
          [
            0x20,
            0,
            0x41,
            2,
            0x48,
            0x04,
            0x7f,
            0x20,
            0,
            0x05,
            0x20,
            0,
            0x41,
            1,
            0x6b,
            0x10,
            ...leb(4),
            0x20,
            0,
            0x41,
            2,
            0x6b,
            0x10,
            ...leb(4),
            0x6a,
            0x0b
          ]
        ],
        ["", "i", [], [0x10, ...leb(5), 0x41, 1, 0x6a]],
        ["i", "i", [], [0x41, 5, 0x41, 7, 0x20, 0, 0x11, 3, 0, 0x6a]],
        [
          "ii",
          "i",
          [],
          [
            0x20,
            0,
            0x45,
            0x04,
            0x40,
            0x20,
            1,
            0x0f,
            0x0b,
            0x20,
            0,
            0x41,
            1,
            0x6b,
            0x20,
            1,
            0x41,
            1,
            0x6a,
            0x12,
            ...leb(7)
          ]
        ],
        ["i", "i", [], [0x20, 0, 0x10, 0]],
        [
          "iiiiiiii",
          "i",
          [],
          [0x02, 0x7f, 0x41, 1, 0x41, 2, 0x41, 3, 0x41, 9, 0x0c, 0, 0x0b, 0x20, 7, 0x6a]
        ],
        ["i", "", [], [0x20, 0, 0x24, 0, 0x00]],
        ["iii", "i", [], [0x20, 0, 0x20, 1, 0x20, 2, 0x1b]],
        ["ii", "iii", [], [0x20, 0, 0x20, 1, 0x02, 2 + 1, 0x0b, 0x20, 0]]
      ],
      {
        imports: [["e", "log", "i", "i"]],
        tables: [[0x70, 1, 3, 5]],
        globals: [
          [0x7f, 1, 0x41, ...sleb(-5), 0x0b],
          [0x7e, 0, 0x42, ...sleb(-7), 0x0b],
          [0x7c, 1, 0x44, 0, 0, 0, 0, 0, 0, 0xf8, 0x3f, 0x0b]
        ],
        elems: [[0, 0x41, 0, 0x0b, ...vec([[3], [2]])]]
      }
    ),
    {
      e: {
        log(x) {
          log.push(x);
          if (x === 13) throw new Error("no");
          return x * 2.9;
        }
      }
    }
  );
  out.push(
    run(e.f0, 20n),
    run(e.f0, 25n),
    [0, 1, 2, 3, -1].map((x) => run(e.f1, x)).join(),
    run(e.f2, 1, 2),
    run(e.f3, 20),
    run(e.f4),
    [0, 1, 2, 3, 99].map((x) => run(e.f5, x)).join(),
    run(e.f6, 100000, 0),
    run(e.f7, 5),
    run(e.f7, 13),
    run(e.f7, 1.9),
    run(e.f8, 1, 1, 1, 1, 1, 1, 1, 33),
    run(e.f9, 77),
    e.g0.value,
    e.g1.value,
    e.g2.value,
    run(e.f10, 4, 5, 0),
    run(e.f10, 4, 5, 1),
    run(e.f11, 8, 9),
    log.join()
  );
  out.push(
    e.t0.length,
    e.t0.get(0) === e.f1,
    e.t0.get(2),
    e.f1.name,
    e.f1.length,
    e.t0.grow(2),
    run(() => e.t0.grow(1)),
    run(() => e.t0.set(2, e.f2)),
    run(e.f5, 2),
    run(() => e.t0.set(2, () => 1)),
    run(() => {
      e.g0.value = 9;
      return e.g0.value;
    }),
    run(() => {
      e.g1.value = 9n;
    })
  );
}
// references
{
  const e = inst(
    mod(
      [
        ["x", "x", [[1, "x"]], [0x20, 0, 0x22, 1, 0x20, 1, 0x1a]],
        ["ix", "", [], [0x20, 0, 0x20, 1, 0x26, 0]],
        ["i", "x", [], [0x20, 0, 0x25, 0]],
        ["i", "i", [], [0x20, 0, 0x25, 0, 0xd1]],
        ["xi", "i", [], [0x20, 0, 0x20, 1, 0xfc, 15, 0]],
        ["ixi", "", [], [0x20, 0, 0x20, 1, 0x20, 2, 0xfc, 17, 0]],
        ["", "i", [], [0xfc, 16, 0]],
        ["", "r", [], [0xd2, 3]],
        ["iii", "", [], [0x20, 0, 0x20, 1, 0x20, 2, 0xfc, 12, 1, 1]],
        ["", "x", [], [0xd0, 0x6f]]
      ],
      {
        tables: [
          [0x6f, 0, 2],
          [0x70, 0, 4]
        ],
        elems: [
          [3, 0, ...vec([[3]])],
          [1, 0, ...vec([[4], [5], [6]])]
        ]
      }
    )
  );
  const o = {};
  out.push(
    e.f0(o) === o,
    e.f0(undefined) === undefined,
    e.f0(null),
    e.f0("s"),
    run(e.f1, 1, o),
    e.f2(1) === o,
    run(e.f3, 1),
    run(e.f3, 0),
    run(e.f1, 2, o),
    run(e.f4, 7, 3),
    run(e.f2, 4),
    run(e.f5, 0, "q", 2),
    run(e.f2, 0),
    run(e.f6),
    e.f7() === e.f3,
    run(e.f8, 1, 1, 2),
    e.t1.get(2) === e.f6,
    run(e.f8, 1, 1, 3),
    e.f9()
  );
}
// what is not a module
{
  const good = mod([["i", "i", [], [0x20, 0]]]);
  const ok = (b) => WebAssembly.validate(b);
  let row = [];
  for (let k = 0; k < good.length; k++) {
    for (const x of [0, 1, 0x7f, 0x80, 0xff, 0x0b]) {
      const b = good.slice();
      b[k] = x;
      row.push(ok(b) ? 1 : 0);
    }
    row.push(ok(good.slice(0, k)) ? 1 : 0);
  }
  out.push(row.join(""));
  const bad = [
    [["i", "i", [], []]],
    [["i", "i", [], [0x20, 1]]],
    [["i", "l", [], [0x20, 0]]],
    [["", "i", [], [0x00]]],
    [["", "i", [], [0x00, 0x6a]]],
    [["", "", [], [0x41, 0]]],
    [["", "i", [], [0x02, 0x40, 0x0c, 1, 0x0b]]],
    [["", "i", [], [0x41, 1, 0x04, 0x7f, 0x41, 1, 0x0b]]],
    [["", "", [], [0x0c, 1]]],
    [["", "", [], [0x23, 0]]],
    [["", "", [], [0x41, 0, 0x28, 2, 0, 0x1a]]],
    [["", "i", [], [0x00, 0x1b]]],
    [["", "i", [], [0x02, 0x7f, 0x41, 1, 0x0d, 0, 0x41, 2, 0x0b]]],
    [["", "", [], [0x03, 0x40, 0x0c, 0, 0x0b]]],
    [["", "i", [], [0x41, 1, 0x41, 1, 0x0f]]],
    [["", "r", [], [0xd2, 0]]],
    [["x", "", [], [0x20, 0, 0x20, 0, 0x41, 0, 0x1b, 0x1a]]]
  ];
  out.push(bad.map((f) => (ok(mod(f)) ? 1 : 0)).join(""));
}
// start, links
{
  let seen = 0;
  const b = mod([["", "", [], [0x41, 3, 0x10, 0, 0x1a]]], {
    imports: [["a", "b", "i", "i"]],
    start: 1
  });
  inst(b, {
    a: {
      b(x) {
        seen = x;
      }
    }
  });
  out.push(seen);
  for (const i of [
    undefined,
    {},
    { a: 1 },
    { a: {} },
    { a: { b: 3 } },
    { a: { b: inst(mod([["i", "i", [], [0x20, 0]]])).f0 } },
    { a: { b: inst(mod([["l", "l", [], [0x20, 0]]])).f0 } }
  ]) {
    try {
      out.push(typeof inst(b, i));
    } catch (e) {
      out.push(e.constructor.name);
    }
  }
}
{
  const b = mod([["i", "i", [], [0x20, 0, 0x41, 1, 0x6a, 0x10, 1]]], {
    imports: [["a", "b", "i", "i"]]
  });
  out.push(run(inst(b, { a: { b: (x) => x } }).f0, 1));
}
// A line with many values shows as a number that depends on each letter.
for (const line of out.map(String)) {
  let sum = 2166136261;
  for (const letter of line) {
    sum = Math.imul(sum ^ letter.codePointAt(0), 16777619);
  }
  print(line.length > 80 ? `${line.slice(0, 12)}… ${sum >>> 0}` : line);
}

// Functions on strings that the page provides.
{
  const e = new TextEncoder(),
    s = (t) => [t.length, ...e.encode(t)];
  const names = [
    ["length", 0],
    ["concat", 1],
    ["charCodeAt", 2],
    ["substring", 3],
    ["equals", 4],
    ["test", 0],
    ["fromCharCode", 5],
    ["cast", 6],
    ["compare", 4]
  ];
  const types = [
    [1, 0x6f, 1, 0x7f],
    [2, 0x6f, 0x6f, 1, 0x64, 0x6f],
    [2, 0x6f, 0x7f, 1, 0x7f],
    [3, 0x6f, 0x7f, 0x7f, 1, 0x64, 0x6f],
    [2, 0x6f, 0x6f, 1, 0x7f],
    [1, 0x7f, 1, 0x64, 0x6f],
    [1, 0x6f, 1, 0x64, 0x6f]
  ];
  const sec = (i, b) => [i, (b.length & 127) | 128, b.length >> 7, ...b];
  const m = new Uint8Array([
    0,
    97,
    115,
    109,
    1,
    0,
    0,
    0,
    ...sec(1, [types.length, ...types.flatMap((t) => [0x60, ...t])]),
    ...sec(2, [
      names.length + 1,
      ...names.flatMap(([n, t]) => [...s("wasm:js-string"), ...s(n), 0, t]),
      ...s("#"),
      ...s("héllo".normalize("NFD").slice(0, 1) + "i"),
      3,
      0x64,
      0x6f,
      0
    ]),
    ...sec(7, [
      names.length + 1,
      ...names.flatMap(([n], k) => [...s(n), 0, k]),
      ...s("hi"),
      3,
      0
    ])
  ]);
  const opt = { builtins: ["js-string"], importedStringConstants: "#" };
  const M = new WebAssembly.Module(m, opt);
  print(
    JSON.stringify(WebAssembly.Module.imports(M)),
    WebAssembly.validate(m),
    WebAssembly.validate(m, opt)
  );
  const {
    instance: { exports: x }
  } = await WebAssembly.instantiate(m, {}, opt);
  const r = (f) => {
    try {
      return f();
    } catch (e) {
      return e.name + (e instanceof WebAssembly.RuntimeError);
    }
  };
  print(
    x.hi.value,
    x.length("abc"),
    x.concat("a", "b"),
    x.charCodeAt("abc", 1),
    x.substring("abcdef", 2, 4),
    x.substring("abc", 2, 1),
    x.equals("a", "a"),
    x.equals(null, null),
    x.equals("a", null),
    x.test(3),
    x.test(""),
    x.fromCharCode(65),
    x.compare("a", "b"),
    x.compare("b", "a")
  );
  print(
    r(() => x.length(3)),
    r(() => x.charCodeAt("a", 1)),
    r(() => x.cast(null)),
    r(() => x.equals(1, "a"))
  );
}
