import {
  array,
  expr,
  assign,
  field,
  index,
  list,
  member,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np");
const data = array(array(2, 4, 6), array(1, 0, 3));
const val = variable("val");
const values = (x: Expr) => method(x, "tolist");

function rejected(key: string, callback: Expr, setup: Expr[]) {
  return probe(
    key,
    expr(
      "type(failure).__name__",
      "failure.kind",
      "failure.kind",
      'zx_get(failure,"kind")'
    ),
    [
      ...setup,
      expr(
        `try:\n        ${callback.py}()\n    except Exception as error:\n        failure = error`,
        `let failure:any; try { ${callback.ts}(); } catch(error:any) { failure=error; }`,
        `local ok, failure=pcall(${callback.lua})`,
        `Value failure=zx_get(zxv_protect(${callback.c}),1);`
      )
    ]
  );
}
function subclass(owner: "matrix" | "memmap") {
  const file = "subclass.bin";
  const setup =
    owner === "matrix"
      ? [assign("val", np("matrix", data, "int32"))]
      : [
          step(method(np("array", data, "int32"), "tofile", file)),
          assign("val", np("memmap", file, "int32", "r+", 0, array(2, 3)))
        ];
  const add = (key: string, x: Expr, extra: Expr[] = []) =>
    probe(`${owner}.${key}`, { ...x, lua: x.lua.replace(".repeat(", '["repeat"](') }, [
      ...setup,
      ...extra
    ]);
  const prop = (k: string) => field(val, k);
  // Matrix reductions preserve a singleton axis. Compare values in C order.
  const run = (k: string, ...args: Arg[]) =>
    add(k, values(method(np("asarray", method(val, k, ...args)), "ravel")));
  const mutate = (k: string, ...args: Arg[]) =>
    add(k, values(val), [step(method(val, k, ...args))]);
  const pair = method(val, "nonzero");
  return [
    ...["T", "mT", "real", "imag"].map((k) => add(k, values(prop(k)))),
    ...["itemsize", "ndim", "size", "device", "nbytes"].map((k) => add(k, prop(k))),
    ...["shape", "strides"].map((k) => add(k, list(prop(k)))),
    ...[
      "all",
      "any",
      "argmax",
      "argmin",
      "argsort",
      "cumprod",
      "cumsum",
      "max",
      "mean",
      "min",
      "prod",
      "std",
      "sum",
      "var"
    ].map((k) => run(k, 1)),
    ...[
      "conj",
      "conjugate",
      "copy",
      "diagonal",
      "flatten",
      "ravel",
      "transpose",
      "view",
      "squeeze",
      "round",
      "byteswap"
    ].map((k) => run(k)),
    add(
      "flags",
      array(
        ...["c_contiguous", "f_contiguous", "writeable"].map((k) =>
          field(prop("flags"), k)
        )
      )
    ),
    add("data", field(prop("data"), "nbytes")),
    add("dtype", field(prop("dtype"), "name")),
    add("ctypes", index(field(prop("ctypes"), "shape"), 0)),
    add("tolist", values(val)),
    add("flat", field(prop("flat"), "index"), []),
    ...(owner === "matrix"
      ? [
          add("base", values(prop("base"))),
          ...["A", "A1", "H", "I"].map((k) => add(k, values(prop(k)))),
          ...["getA", "getA1", "getH", "getI", "getT"].map((k) =>
            add(k, values(method(val, k)))
          )
        ]
      : []),
    ...["itemset", "newbyteorder", ...(owner === "memmap" ? ["ptp"] : [])].map((k) =>
      rejected(
        owner + "." + k,
        moduleCall("fn")("partial", moduleCall("op")("attrgetter", k), val),
        setup
      )
    ),
    ...(owner === "memmap"
      ? [add("base", field(prop("base"), "closed"))]
      : [add("ptp", values(method(val, "ptp", 1)))]),
    add("resize", values(val), [step(method(val, "resize", 3, 2))]),
    add("choose", values(method(val, "choose", array(0, 2, 4, 6, 8, 10, 12)))),
    rejected(
      owner + ".searchsorted",
      moduleCall("fn")("partial", field(val, "searchsorted"), 3),
      setup
    ),
    add("dump", values(np("load", "subclass.pkl", null, true)), [
      step(method(val, "dump", "subclass.pkl"))
    ]),
    add(
      "dumps",
      values(
        method(np("frombuffer", method(val, "dumps"), "uint8"), "take", array(0, 1, -1))
      )
    ),
    add("item", method(val, "item", 1, 2)),
    add("trace", { ...method(val, "trace"), py: "int(val.trace())" }),
    add("nonzero", array(values(index(pair, 0)), values(index(pair, 1)))),
    run("astype", "float32"),
    run("argpartition", 1),
    run("clip", 1, 4),
    run("compress", array(false, true), 0),
    run("dot", array(1, 2, -1)),
    run("getfield", "uint8"),
    run("repeat", 2, 0),
    run("reshape", 3, 2),
    run("swapaxes", 0, 1),
    run("take", array(1, 0), 0),
    run("to_device", "cpu"),
    mutate("sort"),
    mutate("partition", 1),
    mutate("fill", 5),
    mutate("put", array(1, 2), array(7, 8)),
    mutate("setfield", 7, "uint8", 1),
    add("setflags", field(prop("flags"), "writeable"), [
      step(method(val, "setflags", false))
    ]),
    ...["tobytes", "tostring"].map((k) =>
      add(k, {
        ...moduleCall("st")("unpack", "6i", method(val, k)),
        py: `list(np.frombuffer(val.${k}(), dtype='int32'))`
      })
    ),
    add("tofile", values(np("fromfile", "subclass-out.bin", "int32")), [
      step(method(val, "tofile", "subclass-out.bin"))
    ]),
    ...(owner === "memmap"
      ? [
          add("flush", values(np("fromfile", file, "int32")), [
            step(method(val, "fill", 9)),
            step(method(val, "flush"))
          ])
        ]
      : [])
  ];
}

const polynomial = np("poly1d", array(2, -3, 1));
const broadcast = np(
  "broadcast",
  np("array", array(array(1), array(2))),
  np("array", array(3, 4, 5))
);
const matrix = np("array", data);
const iterator = assign("val", np("nditer", matrix, array("multi_index", "c_index")));
const advance = step(method(val, "iternext"));
const flat = field(matrix, "flat");
const advanceFlat = step({ ...method(val, "next"), py: "next(val)" });
const addFn = member("np", "add");
const dtypes = array(np("dtype", "int16"), np("dtype", "float32"), null);
const nextValue = (x: Expr) => ({
  ...field(method(x, "next"), "value"),
  py: `next(${x.py})`
});
export const subclassCases = [
  probe(
    "broadcast.iters",
    array(
      ...[0, 1].map((i) => values(field(index(field(broadcast, "iters"), i), "base")))
    )
  ),
  probe("broadcast.reset", array(field(val, "index"), list(nextValue(val))), [
    assign("val", broadcast),
    advanceFlat,
    advanceFlat,
    step(method(val, "reset"))
  ]),
  probe("ndindex.ndincr", list(nextValue(val)), [
    assign("val", np("ndindex", 2, 3)),
    step(method(val, "ndincr"))
  ]),
  probe("nditer.itviews", values(index(field(val, "itviews"), 0)), [iterator]),
  probe("nditer.copy", array(field(val, "index"), field(variable("other"), "index")), [
    iterator,
    advance,
    assign("other", method(val, "copy")),
    advance
  ]),
  probe(
    "nditer.remove_axis",
    array(list(field(val, "shape")), values(index(field(val, "itviews"), 0))),
    [
      assign("val", np("nditer", matrix, array("multi_index"))),
      step(method(val, "remove_axis", 0))
    ]
  ),
  probe(
    "nditer.remove_multi_index",
    array(
      field(val, "has_multi_index"),
      list(field(val, "shape")),
      field(val, "index")
    ),
    [iterator, advance, step(method(val, "remove_multi_index"))]
  ),
  probe("nditer.enable_external_loop", values(field(val, "value")), [
    assign("val", np("nditer", matrix)),
    step(method(val, "enable_external_loop"))
  ]),
  rejected(
    "nditer.debug_print",
    moduleCall("fn")("partial", field(val, "debug_print"), 123),
    [iterator]
  ),
  probe(
    "busdaycalendar.holidays",
    values(
      method(
        field(
          np(
            "busdaycalendar",
            "1111100",
            array("2024-06-03", "2024-06-02", "2024-05-01", "2024-06-03")
          ),
          "holidays"
        ),
        "astype",
        "int64"
      )
    )
  ),
  probe("ufunc.types", field(addFn, "types")),
  probe("ufunc.ntypes", field(addFn, "ntypes")),
  probe("ufunc.outer", values(method(addFn, "outer", array(2, 3), array(-1, 0, 4)))),
  probe("ufunc.reduce", values(method(addFn, "reduce", matrix, 1))),
  probe("ufunc.accumulate", values(method(addFn, "accumulate", matrix, 0))),
  probe(
    "ufunc.reduceat",
    values(method(addFn, "reduceat", array(1, 2, 3, 4, 5), array(0, 3, 1, 4)))
  ),
  probe("ufunc.at", values(val), [
    assign("val", np("array", array(10, 20, 30))),
    step(method(addFn, "at", val, array(0, 0, -1), array(1, 3, 5)))
  ]),
  probe(
    "ufunc.resolve_dtypes",
    array(...[0, 1, 2].map((i) => field(index(val, i), "name"))),
    [
      assign(
        "val",
        method(addFn, "resolve_dtypes", { ...dtypes, py: `tuple(${dtypes.py})` })
      )
    ]
  ),
  probe("ufunc.signature", field(member("np", "add"), "signature")),
  probe("nditer.dtypes", field(index(field(val, "dtypes"), 0), "name"), [iterator]),
  ...["shape", "iterrange"].map((k) =>
    probe("nditer." + k, list(field(val, k)), [iterator])
  ),
  ...["ndim", "has_delayed_bufalloc", "iterationneedsapi"].map((k) =>
    probe("nditer." + k, field(val, k), [iterator])
  ),
  ...["r", "roots"].map((k) =>
    probe("poly1d." + k, values(np("sort", field(polynomial, k))))
  ),
  ...["integ", "deriv"].map((k) =>
    probe("poly1d." + k, values(field(method(polynomial, k), "coeffs")))
  ),
  ...[
    "alignment",
    "char",
    "flags",
    "hasobject",
    "isalignedstruct",
    "isbuiltin",
    "ndim",
    "num"
  ].map((k) =>
    probe(
      "dtype." + k,
      array(
        ...["int32", "complex128", "float16", "uint8"].map((t) =>
          field(np("dtype", t), k)
        )
      )
    )
  ),
  ...["metadata", "fields", "names", "subdtype"].map((k) =>
    probe("dtype." + k, field(np("dtype", "float64"), k))
  ),
  probe("dtype.descr", field(np("dtype", "int32"), "descr")),
  probe("dtype.base", field(field(np("dtype", "int32"), "base"), "name")),
  probe("dtype.shape", list(field(np("dtype", "int32"), "shape"))),
  probe("dtype.type", field(np("dtype", field(np("dtype", "int32"), "type")), "name")),
  probe(
    "dtype.newbyteorder",
    field(method(np("dtype", "int32"), "newbyteorder", ">"), "str")
  ),
  ...["nin", "nout", "identity", "nargs"].map((k) =>
    probe("ufunc." + k, field(member("np", "add"), k), [], "ufunc-add-" + k)
  ),
  probe("flatiter.base", values(field(flat, "base"))),
  probe("flatiter.copy", values(method(flat, "copy"))),
  probe("flatiter.index", field(val, "index"), [
    assign("val", flat),
    advanceFlat,
    advanceFlat
  ]),
  probe("flatiter.coords", list(field(val, "coords")), [
    assign("val", flat),
    advanceFlat
  ]),
  ...["itersize", "nop", "has_index", "has_multi_index", "index", "iterindex"].map(
    (k) => probe("nditer." + k, field(val, k), [iterator, advance, advance])
  ),
  probe("nditer.multi_index", list(field(val, "multi_index")), [
    iterator,
    advance,
    advance,
    advance
  ]),
  probe("nditer.value", values(field(val, "value")), [iterator, advance]),
  probe("nditer.operands", values(index(field(val, "operands"), 0)), [iterator]),
  probe("nditer.iternext", array(method(val, "iternext"), field(val, "index")), [
    iterator
  ]),
  probe("nditer.finished", field(val, "finished"), [
    iterator,
    ...Array(6).fill(advance)
  ]),
  probe("nditer.reset", field(val, "index"), [
    iterator,
    advance,
    step(method(val, "reset"))
  ]),
  probe("nditer.close", method(val, "close"), [iterator, advance]),
  ...subclass("matrix"),
  ...subclass("memmap"),
  ...["c", "coef", "coeffs", "coefficients"].map((k) =>
    probe("poly1d." + k, values(field(polynomial, k)))
  ),
  ...["o", "order", "variable"].map((k) => probe("poly1d." + k, field(polynomial, k))),
  ...["nd", "ndim", "numiter", "size", "index"].map((k) =>
    probe("broadcast." + k, field(broadcast, k))
  ),
  probe("broadcast.shape", list(field(broadcast, "shape"))),
  ...["name", "itemsize", "kind", "isnative", "byteorder", "str"].map((k) =>
    probe("dtype." + k, field(np("dtype", "int32"), k))
  ),
  ...["min", "max"].map((k) =>
    probe("iinfo." + k, field(np("iinfo", member("np", "int16")), k))
  ),
  ...["tiny", "smallest_normal"].map((k) => {
    const x = field(np("finfo", member("np", "float32")), k);
    return probe("finfo." + k, values(np("log2", np("array", array(x)))));
  }),
  probe(
    "busdaycalendar.weekmask",
    values(field(np("busdaycalendar", "1111000"), "weekmask"))
  )
];
