import {
  array,
  assign,
  expr,
  field,
  index,
  invoke,
  list,
  member,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";

const it = moduleCall("it"),
  fn = moduleCall("fn");
const op = (name: string) => member("operator", name);
const seq = array(-2, 1, 0, 3, 0),
  pool = array(1, 2, 3);
const limit = (x: Expr, n: number) => list(it("islice", x, n));
const twins = variable("twins"),
  f = variable("wrapped"),
  d = variable("descriptor"),
  box = variable("box");
// Lua functions do not have subscript syntax. Read their real ZX attributes
// using the same operator.attrgetter as Python callers.
const attr = (x: Expr, name: string) => ({
  ...field(x, name),
  lua: `operator.attrgetter("${name}")(${x.lua})`
});
const grouped = it("groupby", array(-1, 1, 2, -2, 1), op("abs"));
const cls = expr("int", '"int"', '"int"', 'zx("int")');
const selfPlus = { ...op("add"), py: "(lambda a,b:a+b)" };
const selfMinus = { ...op("sub"), py: "(lambda a,b:a-b)" };
const lifted = variable("lifted");
const objClass = expr("Bag", "Bag", "Bag", "Bag");
const classDef = expr(
  "class Bag: pass",
  "const Bag: any = {};",
  "local Bag = table.torecord({})",
  "Value Bag = zx_object();"
);

function cached(label: string, decorator: Expr) {
  return probe(
    "functools." + label,
    array(
      variable("result"),
      index(variable("info"), 0),
      index(variable("info"), 1),
      index(variable("info"), 3)
    ),
    [
      assign("wrapped", decorator),
      step(invoke(f, -1)),
      step(invoke(f, -2)),
      step(invoke(f, -2)),
      assign("result", invoke(f, -1)),
      assign("info", invoke(attr(f, "cache_info")))
    ]
  );
}

const series = (name: string, ...args: Arg[]) => probe(name, list(it(name, ...args)));
export const itertoolsCases = [
  series("batched", seq, 3),
  series("combinations_with_replacement", pool, 2),
  series("compress", seq, array(0, 1, 0, 1)),
  probe("count", limit(it("count", 5, -3), 4)),
  probe("cycle", limit(it("cycle", pool), 7)),
  ...["dropwhile", "takewhile", "filterfalse"].map((k) => series(k, op("abs"), seq)),
  probe("groupby", {
    ...grouped,
    py: `[[key,list(group)] for key,group in ${grouped.py}]`
  }),
  series("islice", it("count", 3, 4), 1, 8, 3),
  series("pairwise", seq),
  series("permutations", pool, 2),
  series("product", pool, array("a", "b")),
  probe(
    "repeat",
    limit(invoke({ ...member("it", "repeat"), lua: 'it["repeat"]' }, "tick", 3), 6)
  ),
  series("starmap", op("pow"), array(array(2, 5), array(3, 3))),
  probe("tee", array(variable("lead"), variable("lag"), limit(index(twins, 0), 2)), [
    assign("twins", it("tee", it("count", 4, 2), 2)),
    assign("lead", limit(index(twins, 0), 3)),
    assign("lag", limit(index(twins, 1), 2))
  ]),
  series("zip_longest", array(10), array("x", "y")),
  ...["WRAPPER_ASSIGNMENTS", "WRAPPER_UPDATES"].map((k) =>
    probe("functools." + k, list(member("fn", k)))
  ),
  cached("cache", fn("cache", op("neg"))),
  cached("lru_cache", invoke(fn("lru_cache", 1), op("neg"))),
  probe(
    "functools.cached_property",
    array(variable("first"), method(d, "__get__", box, objClass)),
    [
      classDef,
      assign("box", expr("Bag()", "{} as any", "table.torecord({})", "zx_object()")),
      expr("box.value=11", "box.value=11;", "box.value=11", 'zx_set(box,"value",11);'),
      assign("descriptor", fn("cached_property", invoke(op("attrgetter"), "value"))),
      step(method(d, "__set_name__", objClass, "derived")),
      assign("first", method(d, "__get__", box, objClass)),
      expr("box.value=18", "box.value=18;", "box.value=18", 'zx_set(box,"value",18);')
    ]
  ),
  probe(
    "functools.cmp_to_key",
    array(
      method(invoke(f, 1), "__lt__", invoke(f, 2)),
      method(invoke(f, 4), "__lt__", invoke(f, 2))
    ),
    [assign("wrapped", fn("cmp_to_key", op("sub")))]
  ),
  probe("functools.partial", invoke(fn("partial", op("sub"), 12), 7)),
  probe(
    "functools.partialmethod",
    invoke(method(fn("partialmethod", selfMinus, 3), "__get__", 20, cls))
  ),
  probe("functools.singledispatch", array(invoke(f, -5), invoke(f, 2.25)), [
    assign("wrapped", fn("singledispatch", op("abs"))),
    step(invoke(attr(f, "register"), cls, op("pos")))
  ]),
  probe(
    "functools.singledispatchmethod",
    array(invoke(lifted, 3), invoke(lifted, 3.5)),
    [
      assign("descriptor", fn("singledispatchmethod", selfPlus)),
      step(method(d, "register", cls, selfMinus)),
      assign("lifted", method(d, "__get__", 20, cls))
    ]
  ),
  probe(
    "functools.total_ordering",
    array(
      method(objClass, "__ge__", 2, 3),
      method(objClass, "__le__", 3, 3),
      method(objClass, "__gt__", 5, 3)
    ),
    [
      classDef,
      expr(
        "Bag.__lt__ = operator.lt",
        "Bag.__lt__=operator.lt;",
        "Bag.__lt__=operator.lt",
        'zx_set(Bag,"__lt__",operator(lt));'
      ),
      step(fn("total_ordering", objClass))
    ]
  ),
  ...["wraps", "update_wrapper"].map((k) =>
    probe("functools." + k, array(invoke(f, 9), invoke(attr(f, "__wrapped__"), 9)), [
      assign(
        "wrapped",
        k === "wraps"
          ? invoke(fn("wraps", op("pos")), fn("partial", op("neg")))
          : fn("update_wrapper", fn("partial", op("neg")), op("pos"))
      )
    ])
  )
];
