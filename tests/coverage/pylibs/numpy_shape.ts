import {
  array,
  assign,
  field,
  method,
  moduleCall,
  probe,
  index,
  variable,
  list,
  type Expr,
  type Arg
} from "./expressions.ts";

const np = moduleCall("np"),
  v = array(2, 5, 4),
  a = array(array(1, 2, 3), array(4, 5, 6)),
  b = array(a, a),
  x = variable("shared");
const run = (k: string, ...args: Arg[]) => {
  const x = method(np(k, ...args), "tolist");
  return probe(k, { ...x, lua: x.lua.replace("np.repeat", 'np["repeat"]') });
};
const arrays = np("broadcast_arrays", array(array(1), array(2)), v);
export const numpyShapeCases = [
  run("transpose", a),
  run("permute_dims", b, array(2, 0, 1)),
  run("swapaxes", b, 0, 2),
  run("moveaxis", b, 0, -1),
  run("rollaxis", np("array", b), 2),
  run("flip", a),
  run("fliplr", a),
  run("flipud", a),
  run("rot90", a),
  run("roll", a, -1, 1),
  run("ravel", a),
  run("resize", v, array(2, 4)),
  run("squeeze", array(a)),
  run("expand_dims", a, 1),
  run("atleast_1d", 7),
  run("atleast_2d", v),
  run("atleast_3d", v),
  run("repeat", a, array(1, 2, 0), 1),
  run("tile", v, array(2, 2)),
  run("broadcast_to", v, array(2, 3)),
  probe("broadcast_shapes", list(np("broadcast_shapes", array(3, 1), array(1, 2)))),
  probe("broadcast", list(field(np("broadcast", v, a), "shape"))),
  probe(
    "broadcast_arrays",
    array(...[0, 1].map((i) => method(index(arrays, i), "tolist")))
  ),
  ...["shares_memory", "may_share_memory"].map((k) =>
    probe(k, array(np(k, x, np("ravel", x)), np(k, x, np("copy", x))), [
      assign("shared", np("array", a))
    ])
  )
];
