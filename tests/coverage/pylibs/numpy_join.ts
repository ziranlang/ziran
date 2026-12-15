import {
  array,
  method,
  moduleCall,
  probe,
  index,
  type Expr,
  type Arg
} from "./expressions.ts";

const np = moduleCall("np"),
  a = array(1, 2, 3),
  b = array(4, 5, 6),
  m = array(a, b),
  pair = array(m, m);
const run = (k: string, ...args: Arg[]) => probe(k, method(np(k, ...args), "tolist"));
const split = (k: string, x: Expr, ...args: Arg[]) =>
  probe(
    k,
    array(
      ...[0, 1].map((i) => method(index(np(k, np("array", x), ...args), i), "tolist"))
    )
  );
const blocks = array(
  array(np("array", m), np("array", m)),
  array(np("array", m), np("array", m))
);
export const numpyJoinCases = [
  run("concat", pair, 0),
  run("concatenate", pair, 1),
  run("append", m, a),
  run("stack", m, -1),
  ...["vstack", "hstack", "dstack", "row_stack", "column_stack"].map((k) => run(k, m)),
  split("split", m, 2),
  split("array_split", a, 2),
  split("hsplit", m, array(1)),
  split("vsplit", m, 2),
  split("dsplit", pair, array(2)),
  split("unstack", m),
  run("bmat", blocks),
  run("block", blocks)
];
