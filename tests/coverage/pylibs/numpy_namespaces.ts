import {
  array,
  assign,
  expr,
  field,
  index,
  invoke,
  member,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np"),
  ns = (k: string) => member("np", k),
  values = (x: Expr) => method(x, "tolist");
const val = variable("val");
const seq = array(3, 1, 7),
  other = array(5, 9, 2);
const pair = (x: Expr, y: Expr) => ({ ...array(x, y), py: `(${x.py},${y.py})` });
const slice = (start: number, stop: number, by: number) => ({
  ...method(ns("s_"), "__getslice__", start, stop, by),
  py: `slice(${start},${stop},${by})`
});
const axes = pair(slice(2, 5, 1), slice(7, 1, -3));
const get = (k: string, arg: Expr) => method(ns(k), "__getitem__", arg);
const masked = method(
  ns("ma"),
  "array",
  seq,
  null,
  false,
  null,
  array(false, true, false)
);
const type = method(ns("ctypeslib"), "as_ctypes_type", np("dtype", "int32"));
const failure = (feature: string, callback: Expr) =>
  probe(
    feature,
    expr(
      "type(failure).__name__",
      "failure.kind",
      "failure.kind",
      'zx_get(failure,"kind")'
    ),
    [
      expr(
        `try:\n        ${invoke(callback).py}\n    except Exception as error:\n        failure = error`,
        `let failure:any; try { ${invoke(callback).ts}; } catch(error:any) { failure=error; }`,
        `local ok, failure=pcall(${callback.lua})`,
        `Value failure=zx_get(zxv_protect(${callback.c}),1);`
      )
    ],
    `${feature}-rejection`
  );
const partial = moduleCall("fn");
export const numpyNamespaceCases = [
  ...["r_", "c_"].map((k) => probe(k, values(get(k, pair(seq, other))))),
  probe("mgrid", values(get("mgrid", axes))),
  probe("ogrid", array(values(index(val, 0)), values(index(val, 1))), [
    assign("val", get("ogrid", axes))
  ]),
  probe("core", values(method(ns("core"), "array", seq, "float64"))),
  probe("lib", method(field(ns("lib"), "scimath"), "sqrt", 25)),
  probe("char", values(method(ns("char"), "upper", array("rose", "Orchid")))),
  probe("strings", values(method(ns("strings"), "strip", array("  seed ", "leaf\t")))),
  probe(
    "dtypes",
    array(
      ...["Int32", "Float64", "UInt16"].map((k) =>
        field(method(ns("dtypes"), k + "DType"), "name")
      )
    )
  ),
  probe(
    "typing",
    field(field(field(ns("typing"), "NDArray"), "__origin__"), "__name__")
  ),
  probe("ctypeslib", array(field(type, "__name__"), field(invoke(type, -37), "value"))),
  probe(
    "f2py",
    array(
      ...["x, y,", "z", "a,,"].map((s) =>
        method(field(ns("f2py"), "crackfortran"), "stripcomma", s)
      )
    )
  ),
  probe(
    "ma",
    array(
      values(method(val, "compressed")),
      values(method(val, "filled", -1)),
      method(val, "count"),
      method(val, "sum")
    ),
    [assign("val", masked)]
  ),
  {
    ...probe("random", values(method(val, "random_sample", array(2, 3))), [
      assign("val", method(ns("random"), "RandomState", 12345)),
      step(method(val, "random_sample", 311))
    ]),
    tol: 1e-14
  },
  probe(
    "get_include",
    values(method(ns("char"), "endswith", np("get_include"), "/include"))
  ),
  probe("test", field(ns("test"), "module_name")),
  probe("testing", method(ns("testing"), "assert_array_equal", seq, np("array", seq))),
  failure(
    "testing",
    partial("partial", field(ns("testing"), "assert_array_equal"), seq, other)
  ),
  failure("show_runtime", partial("partial", ns("show_runtime"), 1)),
  probe(
    "show_config",
    array(
      ...[
        "Compilers",
        "Machine Information",
        "Build Dependencies",
        "SIMD Extensions"
      ].map((k) => np("isscalar", moduleCall("op")("getitem", val, k)))
    ),
    [assign("val", np("show_config", "dicts"))]
  ),
  probe(
    "info",
    array(
      ...["shape:  (3,)", "type: int32"].map((s) =>
        values(method(ns("char"), "count", method(val, "getvalue"), s))
      )
    ),
    [
      assign("val", moduleCall("streams")("StringIO")),
      step(np("info", np("array", seq, "int32"), 76, val))
    ]
  )
];
