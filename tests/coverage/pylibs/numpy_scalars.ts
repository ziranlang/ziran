import {
  array,
  step,
  assign,
  expr,
  field,
  invoke,
  index,
  value,
  member,
  method,
  moduleCall,
  probe,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";
import type { Probe } from "./cases.ts";

const np = moduleCall("np");
// Abstract descriptors need an instance of a concrete subclass.
const receivers: Record<string, string> = {
  object_: "int64",
  generic: "int64",
  number: "int64",
  integer: "int64",
  signedinteger: "int64",
  unsignedinteger: "uint64",
  floating: "float64",
  inexact: "float64",
  complexfloating: "complex128",
  character: "str_",
  flexible: "str_"
};
const widths: Record<string, number> = {
  bool: 1,
  bool_: 1,
  int8: 1,
  byte: 1,
  uint8: 1,
  ubyte: 1,
  int16: 2,
  short: 2,
  uint16: 2,
  ushort: 2,
  float16: 2,
  half: 2,
  int32: 4,
  intc: 4,
  uint32: 4,
  uintc: 4,
  float32: 4,
  single: 4
};

function rejected(feature: string, fn: Expr, args: Arg[], message = false) {
  const callback = moduleCall("fn")("partial", fn, ...args);
  return probe(
    feature,
    message
      ? expr(
          "str(failure)",
          "failure.message",
          "failure.message",
          'zx_get(failure,"message")'
        )
      : expr(
          "type(failure).__name__",
          "failure.kind",
          "failure.kind",
          'zx_get(failure,"kind")'
        ),
    [
      expr(
        `try:\n        ${callback.py}()\n    except Exception as error:\n        failure = error`,
        `let failure: any; try { ${callback.ts}(); } catch(error: any) { failure = error; }`,
        `local ok, failure = pcall(${callback.lua})`,
        `Value failure=zx_get(zxv_protect(${callback.c}),1);`
      )
    ]
  );
}

export function scalarCases(numeric: string[], abstract: string[]) {
  const out: Probe[] = [];
  for (const owner of [
    ...numeric,
    ...abstract,
    "str_",
    "object_",
    "bytes_",
    "void",
    "record",
    "datetime64",
    "timedelta64"
  ]) {
    const type = receivers[owner] ?? owner;
    const complex = /^(c|complex)/.test(type),
      floating = /^(float|half|single|double|longdouble)/.test(type),
      bool = type.startsWith("bool"),
      text = type === "str_";
    const integer = !complex && !floating && !bool && !text;
    const input = text ? "57" : floating || complex ? 5.25 : 5;
    const binary = ["bytes_", "void", "record"].includes(owner),
      date = owner === "datetime64" || owner === "timedelta64";
    const bytes = expr(
      "b'AB'",
      "new Uint8Array([65,66])",
      'st.pack("2B",65,66)',
      'zx_call(st(pack),"2B",65,66)'
    );
    const z = expr(
      "complex(5.25, -2.5)",
      "({real:5.25,imag:-2.5})",
      "table.torecord({real=5.25,imag=-2.5})",
      'zx_props("real",5.25,"imag",-2.5)'
    );
    const self =
      owner === "object_"
        ? np(owner, np(type, input))
        : binary
          ? np(owner, bytes)
          : date
            ? np(owner, 5, "D")
            : np(type, complex ? z : input);
    const key = (k: string) => `${owner}.${k}`;
    const fn = (k: string) => field(member("np", owner), k);
    const get = (k: string) => method(fn(k), "__get__", self);
    const call = (k: string, ...args: Arg[]) => invoke(fn(k), self, ...args);
    const add = (k: string, x: Expr, setup: Expr[] = []) =>
      out.push(probe(key(k), x, setup));
    const list = (x: Expr) => method(x, "tolist");
    // Normalize extended precision and complex results before JSON serialization.
    function observe(k: string, x: Expr) {
      if (complex) {
        const val = variable("val");
        const part = (name: string) =>
          list(method(field(val, name), "astype", "float64"));
        add(k, array(part("real"), part("imag")), [assign("val", np("asarray", x))]);
      } else if (floating) {
        add(k, list(method(np("asarray", x), "astype", "float64")));
      } else {
        add(k, list(np("asarray", x)));
      }
    }
    const none = (v: Expr) =>
      expr(
        `${v.py} is None`,
        `${v.ts} === null`,
        `${v.lua} == nil`,
        `zx_bool(zx_equal(${v.c}, zx_null()))`
      );
    const extended = ["float128", "longdouble", "complex256", "clongdouble"].includes(
      type
    );
    const octets = (b: Expr) => list(np("frombuffer", b, "uint8"));
    if (text || binary || date || extended) {
      // x87 has ten payload bytes and six indeterminate padding bytes per component.
      function payload(bytes: Expr, swap = false) {
        if (!extended) {
          return octets(bytes);
        }
        const indices = Array.from(
          { length: complex ? 20 : 10 },
          (_, i) => i + 6 * Math.floor(i / 10) + (swap ? 6 : 0)
        );
        return list(
          method(np("frombuffer", bytes, "uint8"), "take", array(...indices))
        );
      }
      add("data", payload(method(get("data"), "tobytes")));
      add("getfield", call("getfield", "uint16", 0));
      if (text || extended) {
        for (const k of ["tobytes", "tostring"]) {
          add(k, payload(call(k)));
        }
      }
      for (const k of ["tofile", "dump", "dumps"]) {
        const path = `scalar-${owner}-${k}.bin`;
        const setup =
          k === "dumps"
            ? []
            : [
                step(method(np("array", array(0), "uint8"), "tofile", path)),
                step(call(k, path))
              ];
        const data =
          k === "dumps"
            ? np("frombuffer", call(k), "uint8")
            : np("fromfile", path, "uint8");
        if (extended) {
          // Skip the BINUNICODE length and x87 padding, whose encoded size varies.
          // Compare the dtype, first significand and exponent, and pickle trailer.
          if (k === "tofile") {
            add(k, payload(method(data, "tobytes")), setup);
          } else {
            const indices = np(
              "concatenate",
              array(np("arange", 117), np("arange", 121, 132), np("arange", -28, 0))
            );
            add(k, list(method(data, "take", indices)), setup);
          }
        } else {
          add(k, list(data), setup);
        }
      }
      if (text || binary) {
        out.push(rejected(key("byteswap"), fn("byteswap"), [self, true], true));
      } else {
        add("byteswap", payload(invoke(fn("tobytes"), call("byteswap")), true));
      }
    } else if (complex) {
      add("byteswap", octets(invoke(fn("tobytes"), call("byteswap"))));
    }
    if (text || binary || date) {
      for (const k of [
        "sum",
        "mean",
        "prod",
        "cumsum",
        "cumprod",
        "std",
        "var",
        "choose",
        "clip",
        ...(date ? [] : ["min", "max"])
      ]) {
        const args = k === "clip" ? [0, 3] : k === "choose" ? [array(2, 3)] : [];
        if (owner === "timedelta64" && ["clip", "sum", "mean", "cumsum"].includes(k)) {
          add(
            k,
            k === "cumsum"
              ? list(method(call(k), "astype", "int64"))
              : method(call(k, ...args), "astype", "int64")
          );
        } else {
          out.push(
            rejected(
              key(k),
              fn(k),
              [self, ...args],
              k !== "choose" &&
                !(
                  (text || owner === "bytes_") &&
                  ["sum", "mean", "cumsum", "std", "var"].includes(k)
                )
            )
          );
        }
      }
    }
    if (owner === "record") {
      const rows = method(
        member("np", "rec"),
        "fromarrays",
        array(array(42), array(7)),
        null,
        null,
        "i2,i4",
        "x,count"
      );
      add("pprint", invoke(fn("pprint"), method(rows, "__getitem__", 0)));
    }
    if (binary || date) {
      for (const [k, args] of Object.entries({
        flatten: [],
        ravel: [],
        reshape: [array(1, 1)],
        take: [array(0, 0)],
        repeat: [3],
        compress: [array(true)]
      })) {
        const result = call(k, ...args);
        const val = variable("val");
        const contents = date
          ? list(method(val, "astype", "int64"))
          : octets(index(method(method(val, "ravel"), "tolist"), 0));
        add(k, array({ ...field(val, "shape"), py: "list(val.shape)" }, contents), [
          assign("val", result)
        ]);
      }
      if (binary) {
        const digits = moduleCall("st")("pack", "2B", 52, 50);
        add(
          "astype",
          invoke(fn("astype"), np(owner, { ...digits, py: "b'42'" }), "int32")
        );
      } else {
        for (const k of ["item", "tolist"]) {
          add(
            k,
            owner === "datetime64"
              ? method(call(k), "isoformat")
              : method(call(k), "total_seconds")
          );
        }
      }
      if (owner === "timedelta64") {
        add("numerator", method(get("numerator"), "astype", "int64"));
        add("denominator", get("denominator"));
        add("is_integer", call("is_integer"));
      }
      if (owner === "record" || owner === "void") {
        for (const k of ["argmin", "argmax"]) {
          out.push(rejected(key(k), fn(k), [self]));
        }
        const rows = method(
          member("np", "rec"),
          "fromarrays",
          array(array(23), array(87)),
          null,
          null,
          "i2,i4",
          "x,y"
        );
        const row = variable("row");
        add(
          "setfield",
          array(
            field(row, "x"),
            field(row, "y"),
            invoke(fn("getfield"), row, "uint8", 1)
          ),
          [
            assign("row", method(rows, "__getitem__", 0)),
            step(invoke(fn("setfield"), row, 63, "uint8", 1))
          ]
        );
        out.push({
          ...rejected(key("setfield"), fn("setfield"), [self, 7, "uint16", 1], true),
          id: `${owner}-setfield-bounds`
        });
      }
    }
    if (owner === "double" || owner === "float64") {
      add("hex", array(call("hex"), invoke(fn("hex"), np(type, -0.125))));
      add("fromhex", invoke(fn("fromhex"), "-0x1.8ap+3"));
    }
    add("base", none(get("base")));
    for (const k of ["device", "itemsize", "nbytes", "ndim", "size"]) {
      add(k, get(k));
    }
    for (const k of ["shape", "strides"]) {
      add(k, { ...get(k), py: `list(${get(k).py})` });
    }
    add(
      "flags",
      array(field(get("flags"), "writeable"), field(get("flags"), "owndata"))
    );
    add("dtype", field(get("dtype"), "name"));
    add("flat", field(get("flat"), "index"));
    for (const k of ["itemset", "newbyteorder", "ptp"]) {
      out.push(rejected(key(k), field(fn(k), "__get__"), [self], true));
    }
    for (const [k, args] of Object.entries({
      diagonal: [],
      trace: [],
      searchsorted: [2],
      nonzero: [],
      sort: [],
      swapaxes: [0, 0],
      setfield: [9, "int8"]
    })) {
      if (k !== "setfield" || !["record", "void"].includes(owner)) {
        out.push(
          rejected(key(k), fn(k), [self, ...args], k === "sort" || k === "swapaxes")
        );
      }
    }
    for (const [k, args] of Object.entries({
      resize: [2],
      setflags: [false],
      fill: [0],
      put: [array(0), array(0)]
    })) {
      if ((binary || date) && ["fill", "put"].includes(k)) {
        if (owner === "void" || owner === "record") {
          out.push(rejected(key(k), fn(k), [self, ...args]));
          continue;
        }
      }
      const val = variable("val"),
        result = invoke(fn(k), val, ...args);
      const unchanged =
        binary || date
          ? date
            ? method(val, "astype", "int64")
            : octets(invoke(fn("tobytes"), val))
          : complex
            ? field(val, "imag")
            : bool
              ? list(np("asarray", val))
              : val;
      add(k, array(none(result), unchanged), [assign("val", self)]);
    }
    if (binary || date) {
      const raw = (b: Expr) => ({
        ...moduleCall("st")("unpack", binary ? "2B" : "8B", b),
        py: `list(${b.py})`
      });
      for (const k of ["tobytes", "tostring"]) {
        add(k, raw(call(k)));
      }
      const read = (v: Expr) =>
        binary ? raw({ ...v, py: `bytes(${v.py})` }) : method(v, "astype", "int64");
      for (const k of ["T", "real", "imag"]) {
        if (owner === "bytes_" && k === "imag") {
          const b = get(k);
          add(k, {
            ...b,
            py: `len(${b.py})`,
            ts: `${b.ts}.length`,
            lua: `#${b.lua}`,
            c: `zx(zx_length(${b.c}))`
          });
        } else {
          add(k, read(get(k)));
        }
      }
      for (const k of ["copy", "view", "transpose", "squeeze", "conj", "conjugate"]) {
        add(k, read(call(k)));
      }
      add("to_device", read(call("to_device", "cpu")));
      if (binary) {
        for (const k of ["item", "tolist"]) {
          add(k, raw(call(k)));
        }
      } else {
        add("astype", call("astype", "int64"));
        for (const k of ["min", "max"]) {
          add(k, read(call(k)));
        }
      }
      for (const k of [
        "all",
        "any",
        "argsort",
        ...(date || owner === "bytes_" ? ["argmin", "argmax"] : [])
      ]) {
        add(k, list(np("asarray", call(k))));
      }
      out.push(rejected(key("round"), fn("round"), [self]));
      continue;
    }
    for (const k of ["T", "real", "imag"]) {
      observe(k, get(k));
    }
    for (const k of [
      "copy",
      "item",
      "tolist",
      "view",
      "transpose",
      "squeeze",
      "flatten",
      "ravel"
    ]) {
      observe(k, call(k));
    }
    observe("reshape", call("reshape", array(1, 1)));
    observe("repeat", call("repeat", 3));
    observe("take", call("take", array(0, 0)));
    observe("compress", call("compress", array(true)));
    observe("to_device", call("to_device", "cpu"));
    if (text) {
      for (const k of ["conj", "conjugate"]) {
        observe(k, call(k));
      }
      for (const k of ["all", "any", "argsort", "argmin", "argmax"]) {
        add(k, list(np("asarray", call(k))));
      }
      add("astype", call("astype", "int32"));
      out.push(rejected(key("round"), fn("round"), [self]));
      continue;
    }
    for (const k of ["all", "any", "argmax", "argmin", "argsort"]) {
      add(k, list(np("asarray", call(k))));
    }
    for (const k of [
      "conj",
      "conjugate",
      "cumprod",
      "cumsum",
      "max",
      "mean",
      "min",
      "prod",
      "round",
      "std",
      "sum",
      "var"
    ]) {
      observe(k, call(k));
    }
    add("astype", list(np("asarray", call("astype", "int32"))));
    observe("clip", call("clip", 0, 3));
    if ((integer || bool) && !(type.startsWith("u") && !widths[type])) {
      add(
        "choose",
        list(np("asarray", invoke(fn("choose"), np(type, 1), array(12, 19))))
      );
    } else {
      out.push(rejected(key("choose"), fn("choose"), [self, array(12, 19)]));
    }
    if (integer && !["generic", "number", "object_"].includes(owner)) {
      for (const k of ["numerator", "denominator"]) {
        add(k, get(k));
      }
      if (!receivers[owner]) {
        add("bit_count", call("bit_count"));
      }
    }
    if (
      (integer && !["generic", "number", "object_"].includes(owner)) ||
      (floating && !receivers[owner])
    ) {
      add("is_integer", call("is_integer"));
    }
    if (floating && !receivers[owner]) {
      const ratio = call("as_integer_ratio");
      add("as_integer_ratio", { ...ratio, py: `list(${ratio.py})` });
    }
    if (!["float128", "longdouble", "complex256", "clongdouble"].includes(type)) {
      for (const k of ["dump", "tofile"]) {
        const path = `scalar-${owner}-${k}.bin`;
        add(k, list(np("fromfile", path, "uint8")), [
          step(method(np("array", array(0), "uint8"), "tofile", path)),
          step(call(k, path))
        ]);
      }
      add("dumps", list(np("frombuffer", call("dumps"), "uint8")));

      const width =
        complex && ["complex128", "cdouble"].includes(type) ? 16 : (widths[type] ?? 8);
      add("data", field(get("data"), "nbytes"));
      add("getfield", call("getfield", "uint8"));
      for (const k of ["tobytes", "tostring"]) {
        const b = call(k);
        add(k, { ...moduleCall("st")("unpack", `${width}B`, b), py: `list(${b.py})` });
      }
      if (!complex) {
        const swapped = method(member("np", type), "tobytes", call("byteswap"));
        add("byteswap", {
          ...moduleCall("st")("unpack", `${width}B`, swapped),
          py: `list(${swapped.py})`
        });
      }
    }
  }
  return [...out, ...stringCases("str_"), ...stringCases("bytes_")];
}

function stringCases(owner: string) {
  const binary = owner === "bytes_";
  const literal = (text: string) =>
    binary
      ? {
          ...moduleCall("st")(
            "pack",
            `${text.length}B`,
            ...Array.from(text, (c) => c.charCodeAt(0))
          ),
          py: `b${JSON.stringify(text)}`
        }
      : value(text);
  const cls = member("np", owner);
  const call = (k: string, text: string, ...args: Arg[]) =>
    method(cls, k, np(owner, literal(text)), ...args);
  const raw = (x: Expr) => method(np("frombuffer", x, "uint8"), "tolist");
  const result = (x: Expr) => (binary ? raw(x) : x);
  const extra: Probe[] = [];
  const add = (k: string, x: Expr) => extra.push(probe(`${owner}.${k}`, x));
  add(
    "join",
    result(call("join", "::", array(literal("a"), literal(""), literal("bc"))))
  );
  const lines = call("splitlines", "a\r\nb\n", true);
  add("splitlines", binary ? array(raw(index(lines, 0)), raw(index(lines, 1))) : lines);
  const table = method(cls, "maketrans", literal("ab"), literal("XY"));
  const mapped = (i: number) => ({ ...index(table, i), lua: `${table.lua}["${i}"]` });
  add("maketrans", binary ? raw(table) : array(mapped(97), mapped(98)));
  add("translate", result(call("translate", "banana", table)));
  if (binary) {
    add("hex", call("hex", "AZ!", ":", 2));
    add("fromhex", raw(method(cls, "fromhex", "00 7f 80 ff")));
    const utf8 = {
      ...moduleCall("st")("pack", "3B", 65, 195, 169),
      py: "b'A\\xc3\\xa9'"
    };
    add("decode", method(cls, "decode", np(owner, utf8), "utf-8"));
  } else {
    add("casefold", call("casefold", "Straße Σς"));
    add("encode", raw(call("encode", "café ☕", "utf-8")));
    add("format", call("format", "{{{1}}} {0:04d}", 37, "id"));
    const mapping = expr(
      `{"name":"ZX","n":7}`,
      `({name:"ZX",n:7})`,
      `table.torecord({name="ZX",n=7})`,
      'zx_props("name","ZX","n",7)'
    );
    add("format_map", call("format_map", "{name}-{n:03d}", mapping));
    for (const [k, items] of Object.entries({
      isdecimal: ["٣9", "²", ""],
      isnumeric: ["½Ⅲ", "一", "A"],
      isidentifier: ["α_9", "9x", "a-b"],
      isprintable: ["a b", "a\nb", ""]
    })) {
      add(k, array(...items.map((t) => call(k, t))));
    }
  }
  const examples: Record<string, [string, ...(string | number)[]]> = {
    capitalize: ["hELLo"],
    center: ["ZX", 7, "-"],
    count: ["abracadabra", "ab"],
    endswith: ["sample", "le"],
    expandtabs: ["A\tB", 4],
    find: ["abracadabra", "ra"],
    index: ["abracadabra", "ca"],
    isalnum: ["A7"],
    isalpha: ["a7"],
    isascii: ["word"],
    isdigit: ["234"],
    islower: ["abc!"],
    isspace: [" \t"],
    istitle: ["One Two"],
    isupper: ["AbC"],
    ljust: ["ZX", 5, "."],
    lower: ["AbC"],
    lstrip: ["  abc  "],
    partition: ["a/b/c", "/"],
    removeprefix: ["pre-test", "pre-"],
    removesuffix: ["test.txt", ".txt"],
    replace: ["a-b-a", "a", "x", 1],
    rfind: ["abracadabra", "ra"],
    rindex: ["abracadabra", "ab"],
    rjust: ["ZX", 6, "!"],
    rpartition: ["a/b/c", "/"],
    rsplit: ["a/b/c", "/", 1],
    rstrip: [" a  "],
    split: ["a/b/c", "/", 1],
    startswith: ["alpha", "al"],
    strip: [".word.", "."],
    swapcase: ["aBCd"],
    title: ["one TWO"],
    upper: ["aBc"],
    zfill: ["-52", 6]
  };
  return extra.concat(
    Object.entries(examples).map(([name, [text, ...args]]) => {
      const result = method(
        member("np", owner),
        name,
        np(owner, literal(text)),
        ...args.map((x) => (typeof x === "string" ? literal(x) : x))
      );
      const key = `${owner}.${name}`;
      if (!binary || /^(is|count|endswith|starts|r?find|r?index)/.test(name)) {
        return probe(key, result);
      }
      const bytes = (v: Expr) => method(np("frombuffer", v, "uint8"), "tolist");
      if (name.endsWith("partition") || name.endsWith("split")) {
        const val = variable("val");
        return probe(
          key,
          array(
            ...Array.from({ length: name.endsWith("partition") ? 3 : 2 }, (_, i) =>
              bytes(index(val, i))
            )
          ),
          [assign("val", result)]
        );
      }
      return probe(key, bytes(result));
    })
  );
}
