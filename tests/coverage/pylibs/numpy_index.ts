import {
  array,
  assign,
  expr,
  field,
  method,
  moduleCall,
  probe,
  index,
  step,
  variable,
  member,
  list as pylist,
  type Expr,
  type Arg
} from "./expressions.ts";

const np = moduleCall("np"),
  v = array(8, 2, 4),
  a = array(array(3, 0, 2), array(0, 5, 9)),
  idx = array(array(2, 0), array(0, 1)),
  flags = array(true, false, true),
  x = variable("target");
const list = (x: Expr) => method(x, "tolist"),
  run = (k: string, ...args: Arg[]) => probe(k, list(np(k, ...args)));
const tuple = (k: string, ...args: Arg[]) =>
  probe(k, array(...[0, 1].map((i) => list(index(np(k, ...args), i)))));
const mut = (k: string, val: Expr, ...args: Arg[]) =>
  probe(k, list(x), [assign("target", np("array", val)), step(np(k, x, ...args))]);
const arr = np("array", a),
  s = np("array", array(array(4, 8), array(7, 1)));
const flat = field(np("array", a), "flat"),
  quad = np("array", array(array(1, 2), array(3, 4)));
const nde = (i: number) => {
  const it = np("ndenumerate", quad);
  return expr(
    `list(${it.py})[${i}]`,
    `${it.ts}[${i}]`,
    `${it.lua}[${i + 1}]`,
    `zx_get(${it.c}, ${i})`
  );
};
export const numpyIndexCases = [
  run("take", a, array(2, 0), 1),
  run("take_along_axis", arr, np("array", idx), 1),
  mut("put", a, array(1, 4), array(2, 7)),
  mut("put_along_axis", a, np("array", idx), np("array", idx), 1),
  mut("copyto", a, 9),
  mut("putmask", v, flags, array(5, 7, 6)),
  mut("place", v, flags, array(9, 4)),
  run("choose", array(0, 1, 0), array(v, array(1, 4, 2))),
  run("compress", flags, a, 1),
  run("extract", flags, v),
  run("select", array(flags), array(v), -1),
  run("piecewise", np("array", v), array(flags), array(-1, 2)),
  tuple("nonzero", a),
  run("flatnonzero", a),
  run("argwhere", a),
  mut("fill_diagonal", a, 7),
  tuple("diag_indices", 3),
  tuple("diag_indices_from", s),
  tuple("triu_indices", 3, 1),
  tuple("tril_indices", 3, -1),
  tuple("triu_indices_from", arr),
  tuple("tril_indices_from", arr, 1),
  run("ravel_multi_index", array(array(0, 1), array(2, 1)), array(2, 3)),
  tuple("mask_indices", 3, member("np", "triu"), 1),
  tuple("unravel_index", array(1, 5), array(2, 3)),
  run("indices", array(2, 3)),
  tuple("ix_", array(0, 1), v),
  tuple("meshgrid", v, array(1, 2)),
  run("insert", v, 1, array(5, 8)),
  run("delete", a, array(0, 2), 1),
  run("trim_zeros", np("array", array(0, 0, 3, 0, 4, 0))),
  probe(
    "flatiter",
    array(expr(`list(${flat.py})`, flat.ts, flat.lua, flat.c), index(flat, 2))
  ),
  probe("ndenumerate", array(nde(0), nde(3))),
  probe("ndindex", pylist(np("ndindex", 2, 2))),
  probe("nditer", pylist(np("nditer", quad)))
];
