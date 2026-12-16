import {
  array,
  field,
  index,
  invoke,
  member,
  method,
  moduleCall,
  probe,
  type Arg,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np"),
  m = (k: string) => member("np", k);
/* np.emath is a namespace module upstream and a namespace record in the
 * adapter: every driver invokes the np.emath.<op> member binding directly. */
const emath = (op: string, ...xs: Arg[]) => invoke(field(m("emath"), op), ...xs);
const unary = [
    "sqrt",
    "exp",
    "log",
    "sin",
    "cos",
    "tan",
    "sinh",
    "cosh",
    "tanh",
    "fabs",
    "floor",
    "ceil",
    "trunc",
    "log2",
    "log10",
    "log1p",
    "expm1",
    "cbrt",
    "asin",
    "arcsin",
    "acos",
    "arccos",
    "atan",
    "arctan",
    "asinh",
    "arcsinh",
    "acosh",
    "arccosh",
    "atanh",
    "arctanh",
    "abs",
    "absolute",
    "exp2",
    "square",
    "negative",
    "positive",
    "real",
    "real_if_close",
    "conj",
    "conjugate",
    "imag",
    "rad2deg",
    "degrees",
    "deg2rad",
    "radians",
    "rint",
    "round",
    "around",
    "fix",
    "sign",
    "sinc",
    "spacing",
    "angle",
    "reciprocal",
    "nan_to_num",
    "i0",
    "bitwise_invert",
    "bitwise_not",
    "invert",
    "bitwise_count",
    "isfinite",
    "isinf",
    "isnan",
    "isneginf",
    "isposinf",
    "logical_not",
    "signbit",
    "iscomplex",
    "isreal"
  ],
  binary = [
    "add",
    "subtract",
    "multiply",
    "power",
    "pow",
    "float_power",
    "divide",
    "true_divide",
    "floor_divide",
    "mod",
    "remainder",
    "fmod",
    "arctan2",
    "atan2",
    "copysign",
    "hypot",
    "minimum",
    "maximum",
    "fmin",
    "fmax",
    "heaviside",
    "ldexp",
    "nextafter",
    "logaddexp",
    "logaddexp2",
    "gcd",
    "lcm",
    "bitwise_and",
    "bitwise_xor",
    "bitwise_or",
    "left_shift",
    "bitwise_left_shift",
    "right_shift",
    "bitwise_right_shift",
    "less",
    "less_equal",
    "greater",
    "greater_equal",
    "equal",
    "not_equal",
    "logical_and",
    "logical_or",
    "logical_xor",
    "isclose"
  ];
const values = (k: string) => {
  if (["acosh", "arccosh"].includes(k)) {
    return array(1, 2, 3);
  }
  if (["sqrt", "log", "log2", "log10", "reciprocal", "log1p"].includes(k)) {
    return array(0.5, 1, 4);
  }
  if (["invert", "bitwise_invert", "bitwise_not", "bitwise_count"].includes(k)) {
    return array(0, 3, -12);
  }
  if (["around", "rint", "round"].includes(k)) {
    return array(-1.5, 0.5, 2.5, 3.5);
  }
  return array(-0.5, 0, 0.75);
};
const tolist = (v: Expr) => method(v, "tolist");
const pair = (name: string, ...args: Arg[]) => {
  const v = np(name, ...args);
  return probe(name, array(tolist(index(v, 0)), tolist(index(v, 1))));
};
export const numpyMathCases = [
  ...unary.map((k) => probe(k, tolist(np(k, values(k))))),
  ...binary.map((k) => probe(k, tolist(np(k, array(2, 3, 4), array(1, 3, 2))))),
  pair("frexp", array(0.5, 1, 3)),
  pair("modf", array(1.2, -2.5)),
  pair("divmod", array(-8, 7), array(3, 2)),
  probe(
    "emath",
    array(
      emath("sqrt", 4),
      field(emath("sqrt", -4), "imag"),
      field(emath("log", -1), "imag"),
      field(emath("log10", -100), "real"),
      field(emath("log10", -100), "imag"),
      field(emath("log2", -8), "imag")
    )
  ),
  probe("abs", np("abs", np("add", emath("sqrt", -9), 4)), [], "abs-complex")
].map((x) => ({ ...x, tol: 1e-6 }));
