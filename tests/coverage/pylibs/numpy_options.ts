import {
  array,
  assign,
  expr,
  field,
  member,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np"),
  a = np("array", array(1, 2, 4), "int64");
const option = (d: Expr, k: string) => ({ ...field(d, k), py: `${d.py}["${k}"]` });
const precision = option(np("get_printoptions"), "precision"),
  divide = option(np("geterr"), "divide");
const context = (name: string, settings: Expr, read: Expr) => {
  const c = variable("scope");
  return probe(name, array(variable("inside"), read), [
    assign("scope", settings),
    step(method(c, "__enter__")),
    assign("inside", read),
    step(method(c, "__exit__", null, null, null))
  ]);
};
const isNone = (v: Expr) =>
  expr(
    `${v.py} is None`,
    `${v.ts} === null`,
    `${v.lua} == nil`,
    `zx_bool(zx_equal(${v.c}, zx_null()))`
  );
export const numpyOptionsCases = [
  probe(
    "get_printoptions",
    array(precision, option(np("get_printoptions"), "threshold"))
  ),
  probe("set_printoptions", variable("changed"), [
    step(np("set_printoptions", 3)),
    assign("changed", precision),
    step(np("set_printoptions", 8))
  ]),
  context("printoptions", np("printoptions", 2), precision),
  probe("geterr", array(divide, option(np("geterr"), "under"))),
  probe("seterr", array(option(variable("prev"), "over"), variable("mode")), [
    assign("prev", np("seterr", null, "ignore")),
    assign("mode", divide),
    step(np("seterr", null, "warn"))
  ]),
  context(
    "errstate",
    np(
      "errstate",
      expr(
        "divide='raise'",
        '{$keywords:{divide:"raise"}}',
        '{["$keywords"]={divide="raise"}}',
        'zx_props("$keywords",zx_props("divide","raise"))'
      )
    ),
    divide
  ),
  probe("geterrcall", isNone(np("geterrcall"))),
  probe("seterrcall", isNone(variable("oldhandler")), [
    assign("oldhandler", np("seterrcall", member("np", "abs"))),
    step(np("seterrcall", null))
  ]),
  probe("getbufsize", np("getbufsize")),
  probe("setbufsize", array(variable("oldsize"), variable("current")), [
    assign("oldsize", np("setbufsize", 1024)),
    assign("current", np("getbufsize")),
    step(np("setbufsize", variable("oldsize")))
  ]),
  ...["array_repr", "array2string", "array_str"].map((k) => probe(k, np(k, a))),
  probe("binary_repr", np("binary_repr", -9, 8)),
  probe("base_repr", np("base_repr", -255, 16, 2)),
  probe("format_float_scientific", np("format_float_scientific", 1.2345, 4)),
  probe("format_float_positional", np("format_float_positional", 0.125, 5))
];
