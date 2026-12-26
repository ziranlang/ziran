import type { Probe } from "./cases.ts";
import {
  array,
  assign,
  expr,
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

const np = moduleCall("np"),
  rec = member("np", "rec"),
  val = variable("val");
const tuple = (a: Arg, b: Arg) => {
  const items = array(a, b);
  return { ...items, py: `tuple(${items.py})` };
};
const values = (x: Expr) => method(x, "tolist");
const numeric = (data: Expr, type = "int16") =>
  method(rec, "array", np("array", data, type));
const matrix = numeric(array(array(3, 0, 2), array(1, 4, 2))),
  vector = numeric(array(4, 1, 3, 2));
const rows = method(
  rec,
  "fromarrays",
  array(array(3, 1, 2), array(1.5, 2, -3)),
  null,
  null,
  "i2,f4",
  "x,y"
);
const p = (k: string, x: Expr, setup: Expr[] = []) =>
  probe(
    "recarray." + k,
    { ...x, lua: x.lua.replace(".repeat(", '["repeat"](') },
    setup
  );
const run = (k: string, a: Expr, ...args: Arg[]) => p(k, values(method(a, k, ...args)));
const mutate = (k: string, a: Expr, ...args: Arg[]) =>
  p(k, values(val), [assign("val", a), step(method(val, k, ...args))]);
const bytes = (x: Expr) => values(np("frombuffer", x, "uint8"));
const pair = method(matrix, "nonzero");

function rejected(k: string, attribute: boolean) {
  const callback = attribute
    ? moduleCall("fn")("partial", moduleCall("op")("attrgetter", k), val)
    : moduleCall("fn")("partial", field(val, k));
  return probe(
    "recarray." + k,
    expr(
      "[type(failure).__name__,str(failure)]",
      "[failure.kind,failure.message]",
      "table.array(failure.kind,failure.message)",
      'zx_list(zx_get(failure,"kind"),zx_get(failure,"message"))'
    ),
    [
      assign("val", rows),
      expr(
        `try:\n        ${callback.py}()\n    except Exception as error:\n        failure = error`,
        `let failure:any; try { ${callback.ts}(); } catch(error:any) { failure=error; }`,
        `local ok, failure=pcall(${callback.lua})`,
        `Value failure=zx_get(zxv_protect(${callback.c}),1);`
      )
    ],
    "recarray-structured-" + k
  );
}

const packed = method(
  rec,
  "fromarrays",
  array(array(0x1234, 0x5678), array(0x3456, 0x789a)),
  null,
  null,
  "u2,u2",
  "lo,hi"
);
const nestedType = array(
  tuple("point", array(tuple("x", "i2"), tuple("y", ">f4"))),
  tuple("label", "U3")
);
const nestedSetup = [
  assign("val", np("recarray", 2, nestedType)),
  step(method(field(val, "point"), "field", "x", array(7, -2))),
  step(method(field(val, "point"), "field", "y", array(1.5, 2.25))),
  step(method(val, "field", "label", array("longer", "café")))
];
const nestedBytes = method(val, "tobytes");
const objects = method(
  rec,
  "fromarrays",
  array(array("red", "blue"), array(2, 4)),
  null,
  null,
  "O,i4",
  "obj,id"
);
const offsetType = (offset: number) =>
  expr(
    `{"names":["x","y"],"formats":["u2","u1"],"offsets":[0,${offset}],"itemsize":4}`,
    `({names:["x","y"],formats:["u2","u1"],offsets:[0,${offset}],itemsize:4})`,
    `table.torecord({names=table.array("x","y"),formats=table.array("u2","u1"),offsets=table.array(0,${offset}),itemsize=4})`,
    `zx_props("names",zx_list("x","y"),"formats",zx_list("u2","u1"),"offsets",zx_list(0,${offset}),"itemsize",4)`
  );
const fortranRecords = np(
  "recarray",
  tuple(2, 2),
  "u1,u1",
  method(packed, "tobytes"),
  0,
  null,
  null,
  null,
  null,
  null,
  false,
  "F"
);
const layoutCases: Probe[] = [
  probe(
    "recarray.dumps",
    bytes(method(fortranRecords, "dumps")),
    [],
    "recarray-fortran-pickle"
  ),
  probe(
    "recarray.dump",
    array(values(val), list(field(val, "strides")), bytes(method(val, "tobytes", "F"))),
    [
      step(method(fortranRecords, "dump", "fortran.pkl")),
      assign("val", np("load", "fortran.pkl", null, true))
    ],
    "recarray-fortran-load"
  ),
  probe(
    "recarray.dtype",
    field(field(np("recarray", 1, np("dtype", offsetType(3))), "dtype"), "descr"),
    [],
    "recarray-explicit-offset-dtype"
  ),
  probe(
    "recarray.field",
    array(values(val), bytes(method(val, "tobytes"))),
    [assign("val", np("recarray", 2, offsetType(1), method(packed, "tobytes")))],
    "recarray-overlap-buffer"
  ),
  probe(
    "recarray.field",
    values(val),
    [
      assign("val", np("recarray", 2, offsetType(1))),
      step(method(val, "field", "x", array(257, 1024))),
      step(method(val, "field", "y", array(3, 7)))
    ],
    "recarray-overlap-alias"
  ),
  probe(
    "recarray.dtype",
    array(
      values(val),
      field(field(val, "dtype"), "descr"),
      bytes(method(val, "tobytes"))
    ),
    [assign("val", np("recarray", 2, offsetType(3), method(packed, "tobytes")))],
    "recarray-offset-padding"
  ),
  probe(
    "recarray.tobytes",
    array(
      bytes(method(field(field(val, "point"), "y"), "tobytes")),
      bytes(method(field(val, "label"), "tobytes"))
    ),
    nestedSetup,
    "recarray-field-byteorder"
  ),
  probe(
    "recarray.dumps",
    bytes(method(objects, "dumps")),
    [],
    "recarray-object-pickle"
  ),
  probe(
    "recarray.dump",
    values(np("load", "objects.pkl", null, true)),
    [step(method(objects, "dump", "objects.pkl"))],
    "recarray-object-load"
  ),
  probe(
    "recarray.dumps",
    bytes(method(packed, "dumps")),
    [],
    "recarray-repeated-dtype"
  ),
  probe(
    "recarray.field",
    array(
      values(val),
      field(field(method(val, "__getitem__", 0), "point"), "x"),
      bytes(nestedBytes)
    ),
    nestedSetup,
    "recarray-nested-unicode"
  ),
  probe(
    "rec",
    values(method(rec, "fromstring", nestedBytes, nestedType)),
    nestedSetup,
    "rec-nested-buffer"
  ),
  probe(
    "recarray.dtype",
    array(
      field(field(val, "dtype"), "descr"),
      field(val, "itemsize"),
      values(method(val, "__getitem__", "ID"))
    ),
    [
      assign(
        "val",
        np(
          "recarray",
          2,
          null,
          null,
          0,
          null,
          "i2,f4",
          "x,y",
          array("ID", "weight"),
          null,
          true
        )
      ),
      step(method(val, "field", 0, array(4, 7)))
    ],
    "recarray-aligned-titles"
  ),
  probe(
    "recarray.strides",
    array(list(field(val, "strides")), values(val)),
    [
      assign(
        "val",
        np("recarray", 2, "u1,u1", method(packed, "tobytes"), 5, {
          ...array(-4),
          py: "(-4,)"
        })
      )
    ],
    "recarray-negative-stride"
  ),
  probe(
    "recarray.strides",
    array(list(field(val, "strides")), values(val)),
    [assign("val", fortranRecords)],
    "recarray-fortran"
  ),
  probe(
    "recarray.getfield",
    array(values(variable("middle")), values(val)),
    [
      assign("val", packed),
      assign("middle", method(val, "getfield", "u2", 1)),
      step(method(variable("middle"), "__setitem__", 1, 0x9876))
    ],
    "recarray-unaligned-write"
  ),
  probe(
    "recarray.setfield",
    values(val),
    [
      assign("val", packed),
      step(method(val, "setfield", array(0x1122, 0x3344), "u2", 1))
    ],
    "recarray-cross-field"
  ),
  probe(
    "recarray.view",
    array(values(variable("raw")), values(val)),
    [
      assign("val", packed),
      assign("raw", method(val, "view", "u1")),
      step(method(variable("raw"), "__setitem__", 2, 17))
    ],
    "recarray-byte-alias"
  ),
  probe(
    "recarray.view",
    array(values(val), values(variable("wide"))),
    [
      assign("val", np("array", array(1, 2, 3, 4), "u2")),
      assign("wide", method(val, "view", array(tuple("x", "u2"), tuple("y", "u2")))),
      step(method(variable("wide"), "__setitem__", "y", array(11, 22)))
    ],
    "recarray-wider-alias"
  ),
  probe(
    "recarray.tobytes",
    bytes(
      method(
        method(
          rec,
          "fromarrays",
          array(array("abcde", "f"), array("ÅBC", "é")),
          null,
          null,
          "S3,U2",
          "tag,name"
        ),
        "tobytes"
      )
    ),
    [],
    "recarray-string-padding"
  ),
  probe(
    "recarray.field",
    array(values(val), field(field(val, "dtype"), "hasobject")),
    [
      assign("val", np("recarray", 2, null, null, 0, null, "O,i4", "obj,id")),
      step(method(val, "field", "id", array(1, 2))),
      step(method(val, "field", "obj", array("red", "blue")))
    ],
    "recarray-object"
  ),
  probe(
    "recarray.dumps",
    bytes(method(rows, "dumps")),
    [],
    "recarray-structured-pickle"
  ),
  probe(
    "recarray.dumps",
    bytes(method(val, "dumps")),
    nestedSetup,
    "recarray-nested-pickle"
  ),
  probe(
    "recarray.dump",
    values(np("load", "nested.pkl", null, true)),
    [...nestedSetup, step(method(val, "dump", "nested.pkl"))],
    "recarray-structured-load"
  ),
  probe(
    "recarray.dtype",
    array(field(field(val, "dtype"), "descr"), values(val)),
    [
      assign(
        "val",
        method(
          np("zeros", 2, np("dtype", array(tuple("x", "i2"), tuple("y", "i4")), true)),
          "view",
          member("np", "recarray")
        )
      ),
      step(method(val, "field", "x", 3))
    ],
    "recarray-aligned-dtype"
  )
];
export const recordCases: Probe[] = [
  ...layoutCases,
  probe(
    "rec",
    values(
      method(
        rec,
        "fromrecords",
        array(array(1, 2), array(3, 4)),
        null,
        null,
        "i2,f4",
        "a,b"
      )
    )
  ),
  probe(
    "record",
    array(bytes(np("record", 4)), bytes(np("record", method(vector, "tobytes"))))
  ),
  probe(
    "recarray",
    array(
      values(val),
      values(field(val, "x")),
      field(method(val, "__getitem__", 1), "y")
    ),
    [
      assign("val", np("recarray", 2, null, null, 0, null, "i2,f4", "x,y")),
      step(method(val, "field", "x", array(7, 8))),
      step(method(val, "field", 1, array(1.5, 2.5)))
    ]
  ),
  p(
    "field",
    array(
      values(method(val, "field", 0)),
      values(method(val, "__getitem__", "y")),
      values(val)
    ),
    [
      assign("val", rows),
      step(method(field(val, "x"), "__setitem__", 1, 9)),
      step(method(method(val, "__getitem__", 0), "__setitem__", "y", 4.5))
    ]
  ),
  p(
    "dtype",
    array(
      list(field(field(rows, "dtype"), "names")),
      field(field(rows, "dtype"), "name"),
      field(field(field(rows, "x"), "dtype"), "name")
    )
  ),
  p("copy", array(values(val), values(variable("dup"))), [
    assign("val", rows),
    assign("dup", method(val, "copy")),
    step(method(variable("dup"), "field", "x", -1))
  ]),
  p("view", values(val), [
    assign("val", rows),
    step(method(method(val, "view"), "field", 0, 7))
  ]),
  p("base", values(field(method(rows, "reshape", 1, 3), "base"))),
  p("reshape", values(field(method(rows, "reshape", 3, 1), "y"))),
  p(
    "flags",
    array(
      ...["writeable", "owndata", "c_contiguous"].map((k) =>
        field(field(rows, "flags"), k)
      )
    )
  ),
  p(
    "data",
    array(
      field(field(rows, "data"), "nbytes"),
      bytes(method(field(rows, "data"), "tobytes"))
    )
  ),
  p("ctypes", index(field(field(rows, "ctypes"), "shape"), 0)),
  p("item", method(rows, "item", 1)),
  p("tolist", values(rows)),
  ...["itemsize", "ndim", "size", "device", "nbytes"].map((k) => p(k, field(rows, k))),
  ...["shape", "strides"].map((k) =>
    p(k, list(field(method(rows, "reshape", 1, 3), k)))
  ),
  ...["T", "mT"].map((k) =>
    p(k, values(field(field(method(rows, "reshape", 1, 3), k), "x")))
  ),
  ...["real", "imag"].map((k) => p(k, values(field(matrix, k)))),
  ...[
    "all",
    "any",
    "argmax",
    "argmin",

    "cumprod",
    "cumsum",
    "max",
    "mean",
    "min",
    "prod",
    "std",
    "sum",
    "var"
  ].map((k) => run(k, matrix, 1)),
  ...["conj", "conjugate"].map((k) => run(k, matrix)),
  ...["flatten", "ravel", "transpose"].map((k) =>
    run(k, method(rows, "reshape", 1, 3))
  ),
  run(
    "argsort",
    method(
      rec,
      "fromarrays",
      array(array(2, 1, 2), array(3, 0, 1)),
      null,
      null,
      "i4,i4",
      "a,b"
    )
  ),
  run("diagonal", matrix),
  run("swapaxes", method(rows, "reshape", 3, 1), 0, 1),
  run("squeeze", method(rows, "reshape", 3, 1)),
  run("astype", matrix, "float32"),
  run("argpartition", rows, 1),
  run("byteswap", rows),
  run("choose", numeric(array(1, 0)), array(array(5, 7), array(3, 4))),
  run("clip", matrix, 1, 3),
  run("compress", rows, array(true, false, true)),
  run("dot", matrix, array(2, 1, -1)),
  run("getfield", rows, "float32", 2),
  run("repeat", rows, 2),
  run("round", numeric(array(1.25, -2.65, 3.01), "float64"), 1),
  run("searchsorted", numeric(array(1, 3, 3, 4)), array(2, 3, 4)),
  run("take", rows, array(2, 0)),
  run("to_device", rows, "cpu"),
  p("trace", method(matrix, "trace")),
  p("nonzero", array(values(index(pair, 0)), values(index(pair, 1)))),
  mutate("sort", rows, -1, "stable", "y"),
  mutate("partition", rows, 1),
  mutate("fill", rows, 5),
  mutate("put", vector, array(1, 2), array(7, 8)),
  mutate("resize", vector, array(2, 2)),
  mutate("setfield", rows, 7, "int16", 0),
  p("setflags", field(field(val, "flags"), "writeable"), [
    assign("val", rows),
    step(method(val, "setflags", false))
  ]),
  p("flat", values(method(field(matrix, "flat"), "copy"))),
  ...["tobytes", "tostring"].map((k) => p(k, bytes(method(rows, k)))),
  p("tofile", values(np("fromfile", "rows.bin", "uint8")), [
    step(method(rows, "tofile", "rows.bin"))
  ]),
  p("dumps", bytes(method(matrix, "dumps"))),
  p("dump", values(np("load", "rows.pkl", null, true)), [
    step(method(matrix, "dump", "rows.pkl"))
  ]),
  probe(
    "rec",
    values(
      method(rec, "fromstring", method(rows, "tobytes"), null, null, 0, "i2,f4", "x,y")
    ),
    [],
    "rec-fromstring"
  ),
  probe(
    "rec",
    values(
      field(method(rec, "fromrecords", array(array(7, 1.5), array(2, 4.25))), "f1")
    ),
    [],
    "rec-infer"
  ),
  probe(
    "recarray.view",
    array(values(val), bytes(method(variable("alias"), "dumps"))),
    [
      assign("val", np("array", array(3, 4, 5), "int32")),
      assign("alias", method(val, "view", member("np", "recarray"))),
      step(method(variable("alias"), "__setitem__", 1, 21))
    ],
    "recarray-numeric-alias"
  ),
  probe(
    "recarray.field",
    values(val),
    [
      assign("val", rows),
      step(method(field(field(method(val, "reshape", 1, 3), "T"), "x"), "fill", 23))
    ],
    "recarray-transposed-field"
  ),
  probe(
    "record",
    values(np("record", tuple(4, 2.5), array(tuple("id", "i2"), tuple("score", "f4")))),
    [],
    "record-structured"
  ),
  probe(
    "recarray.field",
    array(field(variable("first"), "x"), values(val), variable("before")),
    [
      assign("val", rows),
      assign("first", method(val, "__getitem__", 0)),
      assign("before", values(val)),
      step(method(val, "__setitem__", 0, tuple(11, 9.5))),
      step(method(val, "field", "y", 3))
    ],
    "recarray-retained-scalar"
  ),
  probe(
    "recarray.nonzero",
    values(
      index(
        method(
          method(rec, "fromarrays", array(array(0, 1, 0), array(0, 0, 5))),
          "nonzero"
        ),
        0
      )
    ),
    [],
    "recarray-structured-nonzero"
  ),
  ...["sum", "any", "argmax", "round"].map((k) => rejected(k, false)),
  ...["itemset", "newbyteorder", "ptp"].map((k) => rejected(k, true))
].map((x) => ({ ...x, tol: 1e-6 }));
