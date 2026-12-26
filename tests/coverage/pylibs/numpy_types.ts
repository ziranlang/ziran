import { scalarCases } from "./numpy_scalars.ts";
import {
  array,
  assign,
  field,
  index,
  invoke,
  method,
  moduleCall,
  member,
  probe,
  expr,
  step,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np"),
  m = (k: string) => member("np", k),
  v = array(2, 3, 5),
  mat = array(array(1, 2), array(3, 4));
const list = (x: Expr) => method(x, "tolist");
const cast = (op: string, v: Expr) => ({ ...v, py: `${op}(${v.py})` });
const p = (k: string, x: Expr) => probe(k, x);
const numeric = [
    "bool",
    "bool_",
    "int8",
    "byte",
    "int16",
    "short",
    "int32",
    "intc",
    "int64",
    "int_",
    "long",
    "longlong",
    "intp",
    "uint8",
    "ubyte",
    "uint16",
    "ushort",
    "uint32",
    "uintc",
    "uint64",
    "uint",
    "ulong",
    "ulonglong",
    "uintp",
    "float16",
    "half",
    "single",
    "float32",
    "double",
    "float64",
    "float128",
    "longdouble",
    "csingle",
    "complex64",
    "complex128",
    "cdouble",
    "complex256",
    "clongdouble"
  ],
  abstract = [
    "integer",
    "unsignedinteger",
    "signedinteger",
    "inexact",
    "floating",
    "complexfloating",
    "flexible",
    "character",
    "generic",
    "number"
  ];
const scalar = (k: string) => {
  const x = np(k, 7);
  if (
    [
      "csingle",
      "complex64",
      "complex128",
      "complex256",
      "cdouble",
      "clongdouble"
    ].includes(k)
  ) {
    return cast("float", field(x, "real"));
  }
  if (k.startsWith("bool")) {
    return cast("bool", x);
  }
  return cast("float", x);
};
const dtype = (x: Expr) => field(np("dtype", x), "name");
const dtypeOf = (x: Expr) => field(field(x, "dtype"), "name");
const choices: Record<string, string> = {
  generic: "int8",
  number: "float32",
  complexfloating: "complex64",
  floating: "float64",
  flexible: "str_",
  character: "bytes_",
  inexact: "complex128",
  signedinteger: "int16",
  integer: "int64",
  unsignedinteger: "uint8"
};
const oneOf = (k: string, x: Expr) => cast("bool", np("issubdtype", x, m(k)));
const info = (k: string, t: string, ...keys: string[]) =>
  p(k, array(...keys.map((a) => cast("float", field(np(k, m(t)), a)))));
const typed = (k: string) => m(k);
const same = (a: Expr, b: Expr) =>
  expr(
    `${a.py} is ${b.py}`,
    `${a.ts} === ${b.ts}`,
    `${a.lua} == ${b.lua}`,
    `zx_bool(zx_equal(${a.c},${b.c}))`
  );
const contains = (a: Expr, b: Expr) =>
  expr(
    `${b.py} in ${a.py}`,
    `${a.ts}.includes(${b.ts})`,
    `(function() for _,v in ipairs(${a.lua}) do if v == ${b.lua} then return true end end return false end)()`,
    `zx_method(${a.c},"includes",${b.c})`
  );
export const numpyTypesCases = [
  ...scalarCases(numeric, abstract),
  ...numeric.map((k) => p(k, scalar(k))),
  ...abstract.map((k) => p(k, array(oneOf(k, m(choices[k])), oneOf(k, m("bool_"))))),
  p("object_", np("object_", "item")),
  p("str_", cast("str", np("str_", 42))),
  p(
    "bytes_",
    expr(
      "list(np.bytes_(b'AB'))",
      "Array.from(np.bytes_(new Uint8Array([65,66])))",
      'st.unpack("2B", np.bytes_(table.array(65,66)))',
      'zx_call(st(unpack),"2B",zx_call(np(bytes_),zx_list(65,66)))'
    )
  ),
  p("void", dtype(m("void"))),
  p("True_", cast("bool", m("True_"))),
  p("False_", cast("bool", m("False_"))),
  p("newaxis", same(m("newaxis"), expr("None", "null", "nil", "zx_null()"))),
  p("little_endian", m("little_endian")),
  p("ScalarType", contains(m("ScalarType"), m("int32"))),
  p(
    "sctypeDict",
    dtype({ ...field(m("sctypeDict"), "int16"), py: 'np.sctypeDict["int16"]' })
  ),
  p("typecodes", { ...field(m("typecodes"), "Float"), py: 'np.typecodes["Float"]' }),
  p("issubdtype", array(oneOf("integer", m("int16")), oneOf("integer", m("float32")))),
  p("isdtype", np("isdtype", m("float32"), "real floating")),
  p("dtype", array(dtype(m("int16")), field(np("dtype", "float64"), "itemsize"))),
  info("iinfo", "int16", "bits", "min", "max"),
  info("finfo", "float32", "bits", "nmant", "eps"),
  p(
    "can_cast",
    array(np("can_cast", "uint8", "int32"), np("can_cast", "float64", "int16"))
  ),
  ...["promote_types", "result_type"].map((k) =>
    p(k, field(np(k, m("float32"), m("int16")), "name"))
  ),
  p("common_type", dtype(np("common_type", np("array", v, m("int16"))))),
  p("min_scalar_type", field(np("min_scalar_type", 350), "name")),
  p("mintypecode", np("mintypecode", array("d", "f"))),
  p("typename", np("typename", "d")),
  ...["isscalar", "iterable"].map((k) => p(k, array(np(k, 1), np(k, v)))),
  ...["isrealobj", "iscomplexobj"].map((k) => p(k, np(k, v))),
  ...["pi", "e", "euler_gamma"].map((k) => p(k, m(k))),
  ...["inf", "nan"].map((k) =>
    p(k, cast("bool", np(k === "inf" ? "isinf" : "isnan", m(k))))
  ),
  ...["shape", "size", "ndim"].map((k) => p(k, np(k, mat))),
  ...["ndarray", "empty"].map((k) => p(k, field(np(k, array(2, 3)), "shape"))),
  ...[
    "asarray",
    "asanyarray",
    "asarray_chkfinite",
    "ascontiguousarray",
    "asfortranarray",
    "asmatrix",
    "matrix",
    "require",
    "copy",
    "zeros_like",
    "ones_like"
  ].map((k) => p(k, list(np(k, mat)))),
  p("empty_like", field(np("empty_like", np("array", mat)), "shape")),
  p("full_like", list(np("full_like", np("array", mat), 7))),
  p("astype", list(np("astype", np("array", array(3.5, -5.1)), m("int16")))),
  p("isfortran", np("isfortran", np("asfortranarray", mat))),
  ...["ones", "identity", "eye"].map((k) => p(k, list(np(k, 3)))),
  p("full", list(np("full", array(2, 3), 7))),
  p("linspace", list(np("linspace", 0, 2, 5))),
  p("arange", list(np("arange", 3, 12, 2))),
  p("clip", list(np("clip", v, 3, 4))),
  p("where", list(np("where", array(true, false, true), v, array(4, 5, 6)))),
  p("allclose", np("allclose", v, array(2, 3, 5.000001))),
  probe(
    "array",
    array(
      dtypeOf(np("array", array(1, 2))),
      dtypeOf(np("array", array(true, false))),
      dtypeOf(np("array", array(1.5))),
      dtypeOf(np("array", array(invoke(field(m("emath"), "sqrt"), -4)))),
      dtypeOf(np("array", array(true, 1))),
      dtypeOf(np("array", array())),
      dtypeOf(np("array", 5))
    ),
    [],
    "array-dtype-inference"
  ),
  probe(
    "array",
    array(
      list(variable("dflt")),
      list(variable("shared")),
      list(variable("forced")),
      list(variable("view"))
    ),
    [
      assign("src", np("array", array(1, 2))),
      assign("dflt", np("array", variable("src"))),
      assign("shared", {
        ...np("array", variable("src"), "int64", null),
        py: 'np.array(src, "int64", copy=None)'
      }),
      assign("forced", {
        ...np("array", variable("src"), "int64", true),
        py: 'np.array(src, "int64", copy=True)'
      }),
      assign("src2", np("array", array(1, 2))),
      assign("view", {
        ...np("array", variable("src2"), "int64", false),
        py: 'np.array(src2, "int64", copy=False)'
      }),
      step(np("put", variable("src"), array(0), array(9))),
      step(np("put", variable("src2"), array(0), array(9)))
    ],
    "array-copy"
  ),
  probe(
    "arange",
    array(
      list(np("arange", 5, 1, -2)),
      dtypeOf(np("arange", 5)),
      list(np("arange", 0, 1, 0.25)),
      list(np("arange", 254, 260, 1, m("uint8"))),
      dtypeOf(np("arange", 0, 4, 1, m("float32")))
    ),
    [],
    "arange-dtype"
  )
].map((x) => ({ ...x, tol: 1e-6 }));
