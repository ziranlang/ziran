import {
  array,
  assign,
  expr,
  field,
  method,
  moduleCall,
  probe,
  index,
  invoke,
  step,
  variable,
  member,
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
const cursor = variable("cursor");
const partial = moduleCall("fn");
const failure = (feature: string, id: string, callback: Expr, setup: Expr[] = []) =>
  probe(
    feature,
    expr(
      "[type(failure).__name__, str(failure)]",
      "[failure.kind, failure.message]",
      "table.array(failure.kind, failure.message)",
      'zx_list(zx_get(failure,"kind"),zx_get(failure,"message"))'
    ),
    [
      ...setup,
      expr(
        `try:\n        ${invoke(callback).py}\n    except Exception as error:\n        failure = error`,
        `let failure: any; try { ${invoke(callback).ts}; } catch(error: any) { failure = error; }`,
        `local ok, failure = pcall(${callback.lua})`,
        `Value failure=zx_get(zxv_protect(${callback.c}),1);`
      )
    ],
    id
  );
const next = (it: Expr) => ({
  ...field(method(it, "next"), "value"),
  py: `next(${it.py})`
});
const advance = (it: Expr) =>
  step({
    ...next(it),
    lua: method(it, "next").lua
  });
const done = (it: Expr) => ({
  ...field(method(it, "next"), "done"),
  py: `next(${it.py}, "exhausted") == "exhausted"`
});
const self = (it: Expr) =>
  expr(
    `iter(${it.py}) is ${it.py}`,
    `${it.ts}.__iter__() === ${it.ts}`,
    `${it.lua}.__iter__() == ${it.lua}`,
    `zx_bool(zx_equal(zx_method(${it.c}, "__iter__"), ${it.c}))`
  );
const collectFour = (op: string, asList = false) =>
  probe(op, array(...[0, 1, 2, 3].map((i) => variable(`item${i}`))), [
    assign("cursor", np(op, ...(op === "ndindex" ? [2, 2] : [quad]))),
    ...[0, 1, 2, 3].map((i) =>
      assign(`item${i}`, asList ? list(next(cursor)) : next(cursor))
    )
  ]);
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
  probe("ndenumerate", array(variable("first"), variable("last")), [
    assign("cursor", np("ndenumerate", quad)),
    assign("first", next(cursor)),
    advance(cursor),
    advance(cursor),
    assign("last", next(cursor))
  ]),
  collectFour("ndindex"),
  collectFour("nditer", true),
  ...["ndindex", "ndenumerate", "nditer"].map((op) =>
    probe(
      op,
      array(self(cursor), done(cursor), done(cursor)),
      [
        assign("cursor", np(op, ...(op === "ndindex" ? [2, 2] : [quad]))),
        ...[0, 1, 2, 3].map(() => advance(cursor))
      ],
      `${op}-identity-exhaustion`
    )
  ),
  probe(
    "ndindex",
    array(variable("coordinate"), done(cursor), done(cursor)),
    [assign("cursor", np("ndindex")), assign("coordinate", next(cursor))],
    "ndindex-scalar"
  ),
  probe(
    "ndindex",
    array(done(cursor), done(cursor)),
    [assign("cursor", np("ndindex", 2, 0, 3))],
    "ndindex-empty"
  ),
  probe(
    "ndindex",
    array(next(cursor), next(cursor)),
    [assign("cursor", np("ndindex", 1000000, 2))],
    "ndindex-large-partial"
  ),
  probe(
    "ndindex",
    array(variable("first"), variable("second")),
    [
      assign("cursor", np("ndindex", 1000000000, 1000000000)),
      assign("first", next(cursor)),
      assign("second", next(cursor))
    ],
    "ndindex-large-product-partial"
  ),
  probe(
    "ndindex",
    array(variable("first"), variable("second")),
    [
      assign(
        "dimensions",
        field(np("array", array(array(1, 2, 3), array(4, 5, 6))), "shape")
      ),
      assign("cursor", np("ndindex", variable("dimensions"))),
      assign("first", next(cursor)),
      assign("second", next(cursor))
    ],
    "ndindex-tuple-shape"
  ),
  probe(
    "ndenumerate",
    array(variable("first"), next(cursor)),
    [
      assign("target", np("array", array(1, 2), "int16")),
      assign("cursor", np("ndenumerate", x)),
      assign("first", next(cursor)),
      step(method(x, "__setitem__", 1, 9))
    ],
    "ndenumerate-live-parent"
  ),
  probe(
    "ndenumerate",
    array(done(cursor), done(cursor)),
    [assign("cursor", np("ndenumerate", np("array", array())))],
    "ndenumerate-empty"
  ),
  probe(
    "ndenumerate",
    next(cursor),
    [assign("cursor", np("ndenumerate", np("array", 7)))],
    "ndenumerate-scalar"
  ),
  probe(
    "nditer",
    array(
      field(variable("value"), "ndim"),
      field(variable("value"), "shape"),
      field(field(variable("value"), "dtype"), "name"),
      field(field(variable("value"), "flags"), "writeable"),
      field(field(variable("value"), "flags"), "owndata"),
      list(variable("value")),
      list(next(cursor))
    ),
    [
      assign("target", np("array", array(1, 2), "int16")),
      assign("cursor", np("nditer", x)),
      assign("value", next(cursor)),
      step(method(x, "__setitem__", 0, 7))
    ],
    "nditer-scalar-view"
  ),
  probe(
    "nditer",
    array(list(next(cursor)), done(cursor)),
    [assign("cursor", np("nditer", np("array", 3)))],
    "nditer-scalar"
  ),
  probe(
    "nditer",
    array(list(index(variable("pair"), 0)), list(index(variable("pair"), 1))),
    [
      assign("cursor", np("nditer", array(np("array", array(1, 2)), np("array", 9)))),
      assign("pair", next(cursor))
    ],
    "nditer-broadcast-operands"
  ),
  ...["C", "F", "A", "K", "c"].map((order) =>
    probe(
      "nditer",
      array(...[0, 1, 2, 3].map((i) => variable(`value${i}`))),
      [
        assign("cursor", np("nditer", quad, null, null, null, order)),
        ...[0, 1, 2, 3].map((i) => assign(`value${i}`, list(next(cursor))))
      ],
      `nditer-order-${order}`
    )
  ),
  ...["readwrite", "writeonly"].map((access) =>
    probe(
      "nditer",
      array(
        list(x),
        list(variable("value")),
        field(field(variable("value"), "flags"), "writeable")
      ),
      [
        assign("target", np("array", array(1, 2), "int16")),
        assign("cursor", np("nditer", x, null, array(access))),
        assign("value", next(cursor)),
        step(method(variable("value"), "fill", 9))
      ],
      `nditer-${access}`
    )
  ),
  probe(
    "nditer",
    array(field(cursor, "finished"), done(cursor)),
    [assign("cursor", np("nditer", np("array", array()), array("zerosize_ok")))],
    "nditer-zerosize"
  ),
  probe(
    "nditer",
    array(
      variable("first"),
      variable("second"),
      field(cursor, "multi_index"),
      field(cursor, "index"),
      field(cursor, "iterindex"),
      field(cursor, "itersize"),
      field(cursor, "nop"),
      field(cursor, "has_multi_index"),
      field(cursor, "has_index")
    ),
    [
      assign(
        "cursor",
        np("nditer", quad, array("multi_index", "c_index"), null, null, "F")
      ),
      assign("first", list(next(cursor))),
      assign("second", list(next(cursor)))
    ],
    "nditer-multi-index-fortran"
  ),
  probe(
    "nditer",
    array(variable("first"), variable("after"), variable("exhausted")),
    [
      assign("cursor", np("nditer", quad)),
      assign("first", list(next(cursor))),
      advance(cursor),
      step(method(cursor, "reset")),
      assign("after", list(next(cursor))),
      step(method(cursor, "close")),
      assign("exhausted", done(cursor))
    ],
    "nditer-reset-close"
  ),
  probe(
    "nditer",
    array(
      variable("initial"),
      variable("advanced"),
      variable("value"),
      variable("yielded"),
      variable("last"),
      variable("exhausted"),
      field(cursor, "finished")
    ),
    [
      assign("cursor", np("nditer", np("array", array(1, 2, 3)))),
      assign("initial", list(field(cursor, "value"))),
      assign("advanced", method(cursor, "iternext")),
      assign("value", list(field(cursor, "value"))),
      assign("yielded", list(next(cursor))),
      step(method(cursor, "iternext")),
      assign("last", list(field(cursor, "value"))),
      assign("exhausted", method(cursor, "iternext"))
    ],
    "nditer-c-style"
  ),
  probe(
    "nditer",
    array(variable("value"), variable("exhausted")),
    [
      assign("cursor", np("nditer", np("array", array(4)))),
      step(method(cursor, "__enter__")),
      assign("value", list(next(cursor))),
      step(method(cursor, "__exit__", null, null, null)),
      assign("exhausted", done(cursor))
    ],
    "nditer-context"
  ),
  failure(
    "ndindex",
    "ndindex-negative-error",
    partial("partial", member("np", "ndindex"), -1)
  ),
  failure(
    "ndindex",
    "ndindex-fraction-error",
    partial("partial", member("np", "ndindex"), 2.5)
  ),
  failure(
    "ndindex",
    "ndindex-list-shape-error",
    partial("partial", member("np", "ndindex"), array(2, 2))
  ),
  failure(
    "nditer",
    "nditer-empty-error",
    partial("partial", member("np", "nditer"), np("array", array()))
  ),
  failure(
    "nditer",
    "nditer-no-operands-error",
    partial("partial", member("np", "nditer"), array())
  ),
  failure(
    "nditer",
    "nditer-unknown-flag-error",
    partial("partial", member("np", "nditer"), quad, array("unknown"))
  ),
  failure(
    "nditer",
    "nditer-index-flags-error",
    partial("partial", member("np", "nditer"), quad, array("c_index", "f_index"))
  ),
  failure(
    "nditer",
    "nditer-string-flags-error",
    partial("partial", member("np", "nditer"), quad, "multi_index")
  ),
  failure(
    "nditer",
    "nditer-readonly-error",
    partial("partial", field(variable("value"), "fill"), 9),
    [
      assign("target", np("array", array(1, 2))),
      assign("cursor", np("nditer", x)),
      assign("value", next(cursor))
    ]
  ),
  failure("nditer", "nditer-closed-reset-error", field(cursor, "reset"), [
    assign("cursor", np("nditer", quad)),
    step(method(cursor, "close"))
  ]),
  failure(
    "fromiter",
    "fromiter-short-error",
    partial("partial", member("np", "fromiter"), array(1, 2), "int32", 3)
  ),
  failure(
    "fromiter",
    "fromiter-count-fraction-error",
    partial("partial", member("np", "fromiter"), array(1, 2), "int32", 1.5)
  )
];
