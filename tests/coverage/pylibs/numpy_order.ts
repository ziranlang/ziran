import {
  array,
  field,
  method,
  moduleCall,
  probe,
  type Expr,
  type Arg
} from "./expressions.ts";

const np = moduleCall("np"),
  a = array(4, 1, 3, 2),
  b = array(1, 3, 1, 0),
  mat = array(a, b);
const list = (x: Expr) => method(x, "tolist"),
  run = (k: string, ...args: Arg[]) => probe(k, list(np(k, ...args)));
const distinct = (k: string, ...fields: string[]) =>
  probe(k, array(...fields.map((f) => list(field(np(k, b), f)))));
export const numpyOrderCases = [
  run("sort", mat, 0),
  run("argsort", a),
  run("lexsort", mat),
  run("partition", a, 2),
  run("argpartition", a, 2),
  probe("sort_complex", list(np("real", np("sort_complex", a)))),
  run("searchsorted", array(1, 2, 2, 4), array(0, 2, 3, 4), "right"),
  run("digitize", a, array(1, 3, 4)),
  run("unique", b),
  run("unique_values", b),
  distinct("unique_all", "values", "indices", "inverse_indices", "counts"),
  distinct("unique_counts", "values", "counts"),
  distinct("unique_inverse", "values", "inverse_indices"),
  ...["union1d", "setdiff1d", "setxor1d", "intersect1d", "in1d", "isin"].map((k) =>
    run(k, a, b)
  ),
  probe("array_equal", array(np("array_equal", a, b), np("array_equal", b, b))),
  probe("array_equiv", np("array_equiv", array(a, a), a))
];
