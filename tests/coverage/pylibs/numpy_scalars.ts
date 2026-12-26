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
        continue;
      }
      const val = variable("val"),
        result = invoke(fn(k), val, ...args);
      const unchanged =
        binary || date
          ? method(fn("nbytes"), "__get__", val)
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
    if (!complex) {
      observe("clip", call("clip", 0, 3));
    }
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
  return Object.entries(examples).map(([name, [text, ...args]]) => {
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
  });
}
