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
  value,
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
const flatSlice = (start: number | null, stop: number | null, stride: number) => ({
  ...method(cursor, "__getslice__", start, stop, stride),
  py: `cursor[${start ?? ""}:${stop ?? ""}:${stride}]`
});
const collectFour = (op: string, asList = false) =>
  probe(op, array(...[0, 1, 2, 3].map((i) => variable(`item${i}`))), [
    assign("cursor", np(op, ...(op === "ndindex" ? [2, 2] : [quad]))),
    ...[0, 1, 2, 3].map((i) =>
      assign(`item${i}`, asList ? list(next(cursor)) : next(cursor))
    )
  ]);
const outer = variable("outer"),
  inner = variable("inner"),
  middle = variable("middle"),
  nested = variable("nested"),
  cube = method(np("arange", 12), "reshape", 2, 3, 2);
const nestedSetup = (axes: Expr, ...options: Arg[]) => [
  assign("target", cube),
  assign("nested", np("nested_iters", x, axes, ...options)),
  assign("outer", index(nested, 0)),
  assign("inner", index(nested, 1))
];
const nestedAxes = array(array(1), array(0, 2));
export const numpyIndexCases = [
  ...["s_", "index_exp"].flatMap((name) =>
    [
      2,
      null,
      "key",
      array(1, 2),
      field(np("array", array(1, 2)), "shape"),
      field(np("array", 7), "shape")
    ].map((key, i) =>
      probe(
        name,
        expr(
          "[isinstance(result, tuple), result is key, len(result) if isinstance(result, tuple) else -1, result[0] is key if isinstance(result, tuple) and len(result) == 1 else False]",
          "[!!(result != null && result.$tuple), result === key, result != null && result.$tuple ? result.length : -1, !!(result != null && result.$tuple && result.length === 1 && result[0] === key)]",
          'table.array(type(result) == "table" and result["$tuple"] == true, result == key, type(result) == "table" and result["$tuple"] and #result or -1, type(result) == "table" and result["$tuple"] == true and #result == 1 and result[1] == key)',
          'zx_list(zx_bool(!zx_equal(result,zx_null()) && zx_truth(zx_get(result,"$tuple"))),zx_bool(zx_equal(result,key)),!zx_equal(result,zx_null()) && zx_truth(zx_get(result,"$tuple"))?zx(zx_length(result)):zx(-1),zx_bool(!zx_equal(result,zx_null()) && zx_truth(zx_get(result,"$tuple")) && zx_length(result)==1 && zx_equal(zx_get(result,0),key)))'
        ),
        [
          assign("key", { ...value(key), c: `zx(${value(key).c})` }),
          assign("result", {
            ...method(member("np", name), "__getitem__", variable("key")),
            py: `np.${name}[key]`
          })
        ],
        `index-expression-${name}-key-${i}`
      )
    )
  ),
  ...["s_", "index_exp"].flatMap((name) =>
    [
      [null, null, 1],
      [1, 7, 2],
      [null, null, -1],
      [-100, 100, 3]
    ].map((bounds, i) => {
      const [start, stop, stride] = bounds;
      return probe(
        name,
        array(
          field(variable("selected"), "start"),
          field(variable("selected"), "stop"),
          field(variable("selected"), "step"),
          method(variable("selected"), "indices", 8)
        ),
        [
          assign("result", {
            ...method(member("np", name), "__getslice__", start, stop, stride),
            py: `np.${name}[${start ?? ""}:${stop ?? ""}:${stride}]`
          }),
          assign(
            "selected",
            name === "index_exp" ? index(variable("result"), 0) : variable("result")
          )
        ],
        `index-expression-${name}-slice-${i}`
      );
    })
  ),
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
    array(
      array(...[0, 1, 2, 3, 4, 5].map((i) => variable(`item${i}`))),
      method(cursor, "__getitem__", 2)
    ),
    [
      assign("cursor", flat),
      ...[0, 1, 2, 3, 4, 5].map((i) => assign(`item${i}`, next(cursor)))
    ]
  ),
  probe(
    "flatiter",
    array(self(cursor), field(cursor, "index"), field(cursor, "coords")),
    [assign("cursor", field(quad, "flat")), advance(cursor)],
    "flatiter-state"
  ),
  probe(
    "flatiter",
    array(field(cursor, "index"), field(cursor, "coords"), done(cursor), done(cursor)),
    [assign("cursor", field(quad, "flat")), ...[0, 1, 2, 3].map(() => advance(cursor))],
    "flatiter-exhaustion-state"
  ),
  probe(
    "flatiter",
    array(
      expr(
        "cursor.base is target",
        "cursor.base === target",
        "cursor.base == target",
        'zx_bool(zx_equal(zx_get(cursor,"base"),target))'
      ),
      next(cursor),
      next(variable("second")),
      field(cursor, "index"),
      field(variable("second"), "index")
    ),
    [
      assign("target", quad),
      assign("cursor", field(x, "flat")),
      assign("second", field(x, "flat")),
      advance(cursor)
    ],
    "flatiter-independent-parent"
  ),
  ...[
    2,
    -1,
    true,
    false,
    array(3, 0),
    np("array", array(true, false, true, false))
  ].map((key, i) =>
    probe(
      "flatiter",
      array(
        i >= 3 ? list(variable("read")) : variable("read"),
        field(cursor, "index"),
        next(cursor)
      ),
      [
        assign("cursor", field(quad, "flat")),
        advance(cursor),
        advance(cursor),
        assign("read", method(cursor, "__getitem__", key))
      ],
      `flatiter-read-reset-${i}`
    )
  ),
  ...[0, 1].map((i) =>
    probe(
      "flatiter",
      array(list(x), field(cursor, "index"), next(cursor)),
      [
        assign("target", quad),
        assign("cursor", field(x, "flat")),
        advance(cursor),
        step(
          method(cursor, "__setitem__", i ? array(1, 3) : 2, i ? array(8, 9, 7) : 99)
        )
      ],
      `flatiter-write-state-${i}`
    )
  ),
  probe(
    "flatiter",
    array(list(variable("copy")), list(x), field(cursor, "index")),
    [
      assign("target", quad),
      assign("cursor", field(x, "flat")),
      advance(cursor),
      assign("copy", method(cursor, "copy")),
      step(method(variable("copy"), "fill", 8))
    ],
    "flatiter-copy-independent"
  ),
  ...[6, -7, 1.5, "x"].map((key, i) =>
    failure(
      "flatiter",
      `flatiter-error-${i}`,
      partial("partial", field(cursor, "__getitem__"), key),
      [assign("cursor", flat)]
    )
  ),
  failure(
    "flatiter",
    "flatiter-constructor-error",
    partial("partial", member("np", "flatiter"))
  ),
  failure(
    "flatiter",
    "flatiter-readonly-error",
    partial("partial", field(cursor, "__setitem__"), 0, 9),
    [
      assign("target", quad),
      step(method(x, "setflags", false)),
      assign("cursor", field(x, "flat"))
    ]
  ),
  ...[
    [null, null, -1],
    [null, null, -2],
    [1, 5, 2],
    [-99, 99, 1],
    [99, null, -1],
    [null, -1, -1],
    [-99, null, -1],
    [99, -99, 2]
  ].map(([start, stop, stride], i) =>
    probe(
      "flatiter",
      array(list(variable("read")), field(cursor, "index")),
      [
        assign("cursor", flat),
        advance(cursor),
        assign("read", flatSlice(start, stop, stride as number))
      ],
      `flatiter-slice-${i}`
    )
  ),
  ...[0, 1, 2].map((i) =>
    probe(
      "flatiter",
      array(list(x), field(cursor, "index")),
      [
        assign("target", quad),
        assign("cursor", field(x, "flat")),
        advance(cursor),
        step({
          ...method(
            cursor,
            "__setslice__",
            i === 2 ? 3 : 0,
            i === 2 ? -1 : 4,
            i === 2 ? -1 : 1,
            i === 1 ? array() : array(8, 9, 7)
          ),
          py: `cursor[${i === 2 ? "::-1" : ":"}] = ${i === 1 ? "[]" : "[8,9,7]"}`
        })
      ],
      `flatiter-slice-write-${i}`
    )
  ),
  probe(
    "flatiter",
    list(x),
    [
      assign("target", quad),
      step(
        expr(
          "target.flat = [2,3]",
          "target.flat = [2,3]",
          'target["flat"] = table.array(2,3)',
          'zx_set(target,"flat",zx_list(2,3))'
        )
      )
    ],
    "flatiter-attribute-assignment"
  ),
  probe(
    "flatiter",
    array(field(cursor, "index"), next(cursor)),
    [
      assign("target", quad),
      assign("cursor", field(x, "flat")),
      advance(cursor),
      assign("read", method(cursor, "__getitem__", field(np("array", 0), "shape")))
    ],
    "flatiter-empty-tuple-preserves-state"
  ),
  probe(
    "flatiter",
    array(
      list(variable("view")),
      list(x),
      field(cursor, "index"),
      np("iterable", cursor),
      np("isscalar", cursor),
      np("shape", cursor)
    ),
    [
      assign("target", quad),
      assign("cursor", field(x, "flat")),
      advance(cursor),
      assign("view", np("asarray", cursor)),
      step(method(variable("view"), "fill", 9))
    ],
    "flatiter-array-protocol"
  ),
  ...[array(1.5, 2.9), array("1", "2")].map((key, i) =>
    probe(
      "flatiter",
      list(method(cursor, "__getitem__", key)),
      [assign("cursor", flat)],
      `flatiter-list-cast-${i}`
    )
  ),
  ...[
    np("array", array(1, 2), "float64"),
    np("array", array(true, false, true, false, true, false, true)),
    np("array", array(array(true, false)))
  ].map((key, i) =>
    failure(
      "flatiter",
      `flatiter-advanced-error-${i}`,
      partial("partial", field(cursor, "__getitem__"), key),
      [assign("cursor", flat)]
    )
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
  probe(
    "nested_iters",
    array(
      self(outer),
      self(inner),
      field(outer, "itersize"),
      field(inner, "itersize"),
      field(outer, "multi_index"),
      field(inner, "multi_index"),
      list(field(outer, "value")),
      list(field(inner, "value"))
    ),
    nestedSetup(nestedAxes, array("multi_index")),
    "nested-iters-initial-state"
  ),
  probe(
    "nested_iters",
    array(
      variable("first"),
      variable("second"),
      variable("parent"),
      list(field(inner, "value")),
      field(inner, "multi_index")
    ),
    [
      ...nestedSetup(nestedAxes, array("multi_index")),
      assign("first", list(next(inner))),
      assign("second", list(next(inner))),
      assign("parent", list(next(outer)))
    ],
    "nested-iters-first-parent-preserves-child"
  ),
  probe(
    "nested_iters",
    array(list(field(inner, "value")), field(inner, "multi_index"), list(next(inner))),
    [
      ...nestedSetup(nestedAxes, array("multi_index")),
      advance(inner),
      advance(inner),
      advance(outer),
      advance(outer)
    ],
    "nested-iters-parent-next-resets-child"
  ),
  probe(
    "nested_iters",
    array(
      variable("advanced"),
      variable("before"),
      list(field(inner, "value")),
      field(inner, "multi_index"),
      list(next(outer)),
      list(next(inner))
    ),
    [
      ...nestedSetup(nestedAxes, array("multi_index")),
      assign("advanced", method(outer, "iternext")),
      assign("before", list(next(inner))),
      advance(inner),
      step(method(outer, "reset"))
    ],
    "nested-iters-reset-descendants"
  ),
  probe(
    "nested_iters",
    array(
      variable("exhausted"),
      list(field(inner, "value")),
      field(inner, "finished"),
      done(outer)
    ),
    [
      ...nestedSetup(nestedAxes),
      step(method(outer, "iternext")),
      step(method(outer, "iternext")),
      advance(inner),
      advance(inner),
      assign("exhausted", method(outer, "iternext"))
    ],
    "nested-iters-exhaustion-preserves-child"
  ),
  probe(
    "nested_iters",
    array(
      variable("before"),
      variable("after"),
      list(field(middle, "value")),
      list(field(inner, "value"))
    ),
    [
      assign("target", cube),
      assign("nested", np("nested_iters", x, array(array(0), array(1), array(2)))),
      assign("outer", index(nested, 0)),
      assign("middle", index(nested, 1)),
      assign("inner", index(nested, 2)),
      advance(inner),
      advance(inner),
      step(method(middle, "iternext")),
      assign("before", list(field(inner, "value"))),
      step(method(outer, "iternext")),
      assign("after", list(field(inner, "value"))),
      step(method(outer, "reset"))
    ],
    "nested-iters-three-level-reset"
  ),
  probe(
    "nested_iters",
    array(
      variable("retained"),
      list(variable("view")),
      list(x),
      field(field(variable("view"), "flags"), "writeable"),
      field(field(variable("view"), "flags"), "owndata")
    ),
    [
      ...nestedSetup(nestedAxes, null, array("readwrite")),
      assign("view", next(inner)),
      step(method(variable("view"), "fill", 9)),
      step(method(outer, "iternext")),
      step(method(field(inner, "value"), "fill", 8)),
      assign("retained", list(variable("view"))),
      step(method(outer, "reset"))
    ],
    "nested-iters-writable-retained-view"
  ),
  ...["C", "F", "A", "K"].map((order) =>
    probe(
      "nested_iters",
      array(
        array(...[0, 1, 2, 3, 4, 5].map((i) => variable(`value${i}`))),
        field(outer, "multi_index"),
        list(field(inner, "value"))
      ),
      [
        ...nestedSetup(
          array(array(1, 0), array(2)),
          array("multi_index"),
          null,
          null,
          order
        ),
        ...[0, 1, 2, 3, 4, 5].map((i) => assign(`value${i}`, list(next(outer))))
      ],
      `nested-iters-order-${order}`
    )
  ),
  ...["c_index", "f_index"].map((flag) =>
    probe(
      "nested_iters",
      array(
        field(outer, "index"),
        field(outer, "iterindex"),
        field(outer, "multi_index"),
        field(inner, "index"),
        field(inner, "iterindex")
      ),
      [
        ...nestedSetup(
          array(array(0, 1), array(2)),
          array("multi_index", flag),
          null,
          null,
          "F"
        ),
        advance(outer),
        advance(outer),
        advance(outer),
        advance(inner),
        advance(inner)
      ],
      `nested-iters-${flag}`
    )
  ),
  probe(
    "nested_iters",
    array(
      field(outer, "itersize"),
      field(inner, "itersize"),
      list(index(variable("before"), 0)),
      list(index(variable("before"), 1)),
      list(index(variable("after"), 0)),
      list(index(variable("after"), 1))
    ),
    [
      assign("target", method(np("arange", 6), "reshape", 2, 3)),
      assign(
        "nested",
        np(
          "nested_iters",
          array(x, np("array", array(array(10, 20, 30)))),
          array(array(0), array(1))
        )
      ),
      assign("outer", index(nested, 0)),
      assign("inner", index(nested, 1)),
      advance(inner),
      assign("before", next(inner)),
      step(method(outer, "iternext")),
      assign("after", next(inner))
    ],
    "nested-iters-broadcast-operands"
  ),
  ...[array(array(), array()), array(array(0), array()), array(array(), array(1))].map(
    (axes, i) =>
      probe(
        "nested_iters",
        array(
          field(outer, "itersize"),
          field(inner, "itersize"),
          list(next(outer)),
          list(next(inner))
        ),
        nestedSetup(axes),
        `nested-iters-empty-group-${i}`
      )
  ),
  ...[array(0, 3), array(2, 0), array(0, 0)].map((shape, i) =>
    probe(
      "nested_iters",
      array(
        field(outer, "itersize"),
        field(inner, "itersize"),
        field(outer, "finished"),
        field(inner, "finished")
      ),
      [
        assign(
          "nested",
          np(
            "nested_iters",
            np("empty", shape),
            array(array(0), array(1)),
            array("zerosize_ok")
          )
        ),
        assign("outer", index(nested, 0)),
        assign("inner", index(nested, 1))
      ],
      `nested-iters-zerosize-${i}`
    )
  ),
  probe(
    "nested_iters",
    array(list(field(inner, "value")), field(inner, "finished")),
    [...nestedSetup(nestedAxes), step(method(outer, "close"))],
    "nested-iters-parent-close-keeps-child"
  ),
  ...[
    null,
    array(),
    array(array(0)),
    array(0, 1),
    array(array(0), array(0)),
    array(array(-1), array(0)),
    array(array(64), array(0)),
    array(array(null), array(1)),
    array(array(0.5), array(1)),
    array(array(3), array(0))
  ].map((axes, i) =>
    failure(
      "nested_iters",
      `nested-iters-axes-error-${i}`,
      partial("partial", member("np", "nested_iters"), cube, axes, array())
    )
  ),
  failure(
    "nested_iters",
    "nested-iters-remapped-broadcast-error",
    partial(
      "partial",
      member("np", "nested_iters"),
      array(quad, np("array", array(1, 2, 3))),
      array(array(0), array(1))
    )
  ),
  failure(
    "nested_iters",
    "nested-iters-operand-rank-error",
    partial(
      "partial",
      member("np", "nested_iters"),
      array(quad, np("array", array(1))),
      array(array(0), array(1))
    )
  ),
  failure(
    "nested_iters",
    "nested-iters-readonly-error",
    partial("partial", field(variable("view"), "fill"), 9),
    [...nestedSetup(nestedAxes), assign("view", next(inner))]
  ),
  failure(
    "nested_iters",
    "nested-iters-zero-size-error",
    partial(
      "partial",
      member("np", "nested_iters"),
      np("empty", array(0, 2)),
      array(array(0), array(1))
    )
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
