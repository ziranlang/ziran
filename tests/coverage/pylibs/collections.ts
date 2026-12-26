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
  type Expr,
  type Arg
} from "./expressions.ts";

const col = (name: string, ...args: Arg[]) =>
  invoke({ ...member("col", name), py: `collections.${name}` }, ...args);
const heap = moduleCall("heapq"),
  bisect = moduleCall("bisect"),
  it = moduleCall("it");
const d = variable("bucket"),
  copy = variable("clone"),
  result = variable("result");
const pairs = array(array("a", 3), array("b", 1), array("c", 2));
const ordered = col("OrderedDict", pairs);
const items = (x: Expr) => list(method(x, "items"));
const factory = invoke(member("fn", "partial"), member("operator", "add"), 5, 7);
const counter = col("Counter", "abacac");
const asList = (x: Expr) => list(it("chain", x));

function queue(name: string, ...args: Arg[]) {
  const start = assign("bucket", col("deque", array(1, 2, 1, 4), 5));
  const call = method(d, name, ...args);
  const f = (x: Expr, ...steps: Expr[]) => probe("deque." + name, x, [start, ...steps]);
  if (name === "maxlen") {
    return f(field(d, name));
  }
  if (name === "copy") {
    return f(
      array(asList(copy), asList(d), field(copy, "maxlen")),
      assign("clone", call),
      step(method(d, "popleft"))
    );
  }
  if (name === "count" || name === "index") {
    return f(call);
  }
  if (name === "pop" || name === "popleft") {
    return f(array(result, asList(d)), assign("result", call));
  }
  return f(asList(d), step(call));
}

function mapping(type: string) {
  const initial =
    type === "Counter"
      ? counter
      : type === "OrderedDict"
        ? ordered
        : col("defaultdict", factory, pairs);
  const f = (k: string, x: Expr, ...steps: Expr[]) =>
    probe(type + "." + k, x, [assign("bucket", initial), ...steps]);
  const change = type === "Counter" ? "adc" : array(array("b", 70), array("d", 99));
  const made = method(d, "fromkeys", array("a", "b", "a"), 8);
  const fromKeys =
    type !== "Counter"
      ? f("fromkeys", items(made))
      : f(
          "fromkeys",
          expr("caught", "caught", "err.kind", 'zx_get(zx_get(check,1),"kind")'),
          expr(
            `try:\n        ${made.py}\n    except NotImplementedError:\n        caught = NotImplementedError.__name__`,
            `let caught = ""; try { ${made.ts}; } catch (err: any) { caught = err.kind; }`,
            `local ok,err=pcall(bucket.fromkeys,table.array("a","b","a"),8)`,
            `Value check=zxv_protect(zx_call(fn(partial),zx_get(bucket,"fromkeys"),zx_list("a","b","a"),8));`
          )
        );
  return [
    ...["keys", "values", "items"].map((k) => f(k, list(method(d, k)))),
    f(
      "get",
      array(
        method(d, "get", "a"),
        method(d, "get", "missing", -7),
        list(method(d, "keys"))
      )
    ),
    f("clear", items(d), step(method(d, "clear"))),
    f(
      "copy",
      array(items(copy), items(d)),
      assign("clone", method(d, "copy")),
      step(method(d, "pop", "a"))
    ),
    f(
      "pop",
      array(result, method(d, "pop", "unknown", -2), items(d)),
      assign("result", method(d, "pop", "b"))
    ),
    f("popitem", array(result, items(d)), assign("result", method(d, "popitem"))),
    f(
      "setdefault",
      array(result, method(d, "setdefault", "a", 90), items(d)),
      assign("result", method(d, "setdefault", "d", 5))
    ),
    f("update", items(d), step(method(d, "update", change))),
    fromKeys
  ];
}

const h = variable("heap");

function heapOp(name: string, ...args: Arg[]) {
  const call = heap(name, h, ...args);
  return probe("heapq." + name, name === "heappush" ? h : array(result, h), [
    assign("heap", array(1, 4, 3, 7, 6)),
    assign("result", call)
  ]);
}

const key = member("operator", "abs");
const absKey = { ...key, py: "key=operator.abs" };
const reverseByMagnitude = expr(
  "key=operator.abs, reverse=True",
  "{$keywords: {key: operator.abs, reverse: true}}",
  'table.torecord({["$keywords"]=table.torecord({key=operator.abs, reverse=true})})',
  'zx_props("$keywords",zx_props("key",operator(abs),"reverse",zx_bool(1)))'
);
const xs = variable("xs");
const first = variable("first"),
  second = variable("second");

function userList(k: string, ...args: Arg[]) {
  const start = assign("bucket", col("UserList", array(4, 7, 4, 2)));
  const call = method(d, k, ...args);
  const data = field(d, "data");
  if (k === "count" || k === "index" || k === "pop") {
    return probe("UserList." + k, array(result, data), [start, assign("result", call)]);
  }
  return probe("UserList." + k, data, [start, step(call)]);
}

function userMappings() {
  const dict = (k: string, observation: Expr, ...steps: Expr[]) =>
    probe("UserDict." + k, observation, [
      assign("bucket", col("UserDict", pairs)),
      ...steps
    ]);
  const chain = (k: string, observation: Expr, ...steps: Expr[]) =>
    probe("ChainMap." + k, observation, [
      assign("first", ordered),
      assign("second", col("OrderedDict", array(array("c", 11), array("d", 13)))),
      assign("bucket", col("ChainMap", first, second)),
      ...steps
    ]);
  return [
    ...["keys", "values", "items"].flatMap((k) => [
      dict(k, list(method(d, k)), step(method(d, "__setitem__", "b", 81))),
      chain(k, list(method(d, k)), step(method(second, "__setitem__", "e", 17)))
    ]),
    dict(
      "copy",
      array(items(copy), items(d)),
      assign("clone", method(d, "copy")),
      step(method(copy, "__setitem__", "b", 40)),
      step(method(d, "pop", "a"))
    ),
    dict("fromkeys", items(method(d, "fromkeys", array("b", "a", "b"), 17))),
    dict("popitem", array(result, items(d)), assign("result", method(d, "popitem"))),
    chain(
      "clear",
      array(items(d), items(first), items(second)),
      step(method(d, "clear"))
    ),
    chain(
      "copy",
      array(items(copy), items(d)),
      assign("clone", method(d, "copy")),
      step(method(copy, "__setitem__", "a", -31)),
      step(method(second, "__setitem__", "d", 23))
    ),
    chain("fromkeys", items(method(d, "fromkeys", array("x", "y", "x"), 5))),
    chain(
      "parents",
      array(items(copy), items(d)),
      assign("clone", field(d, "parents")),
      step(method(second, "__setitem__", "e", 45)),
      step(method(copy, "__setitem__", "c", -9))
    ),
    chain(
      "pop",
      array(result, method(d, "pop", "d", -1), items(d), items(first)),
      assign("result", method(d, "pop", "c"))
    ),
    chain(
      "popitem",
      array(result, items(d), items(second)),
      assign("result", method(d, "popitem"))
    ),
    chain(
      "setdefault",
      array(result, method(d, "setdefault", "x", 60), items(first), items(d)),
      assign("result", method(d, "setdefault", "d", 90))
    ),
    chain(
      "update",
      array(items(d), items(first), items(second)),
      step(method(d, "update", array(array("b", 11), array("d", 15), array("x", 6))))
    ),
    dict(
      "get",
      array(method(d, "get", "b"), method(d, "get", "missing", -1), items(d))
    ),
    dict("clear", items(d), step(method(d, "clear"))),
    dict(
      "pop",
      array(result, method(d, "pop", "unknown", -1), items(d)),
      assign("result", method(d, "pop", "a"))
    ),
    dict(
      "setdefault",
      array(result, method(d, "setdefault", "c", 99), items(d)),
      assign("result", method(d, "setdefault", "d", 8))
    ),
    dict(
      "update",
      items(d),
      step(method(d, "update", array(array("b", -3), array("x", 9))))
    ),
    chain(
      "get",
      array(method(d, "get", "c"), method(d, "get", "d"), method(d, "get", "z", 99))
    ),
    chain(
      "new_child",
      array(items(copy), items(d)),
      assign(
        "clone",
        method(d, "new_child", col("OrderedDict", array(array("a", -2))))
      ),
      step(method(first, "__setitem__", "b", 42)),
      step(method(copy, "__setitem__", "d", 11))
    )
  ];
}

function userString(k: string, text: string, wrapped: boolean, ...args: Arg[]) {
  const output = method(d, k, ...args);
  return probe(
    "UserString." + k,
    array(wrapped ? field(output, "data") : output, field(d, "data")),
    [assign("bucket", col("UserString", text))]
  );
}

function userStringPredicates() {
  const cases = {
    isalnum: ["café三½", "a b", ""],
    isalpha: ["αβ三", "AⅢ", ""],
    isascii: ["AZ\t9", "é", ""],
    isdecimal: ["٣9", "²", ""],
    isdigit: ["٣²", "½", ""],
    isidentifier: ["_π9", "á", "9abc", "x-y", ""],
    islower: ["α2ß", "A1", "42", ""],
    isnumeric: ["三Ⅲ½", "A", ""],
    isprintable: ["a 🦉", "a\nb", " ", ""],
    isspace: [" \t\n", " a", ""],
    istitle: ["ǅelta Foo", "FooBAR", "123", ""],
    isupper: ["ΓΣ9", "Ábc", "2", ""]
  };
  return Object.entries(cases).map(([name, texts]) =>
    probe(
      "UserString." + name,
      array(...texts.map((text) => method(col("UserString", text), name)))
    )
  );
}

const fields = expr(
  '{"name":"ZX","n":7}',
  '({name:"ZX",n:7})',
  'table.torecord({name="ZX",n=7})',
  'zx_props("name","ZX","n",7)'
);
const translation = method(d, "maketrans", "a🦉", "éZ", "!");
const translated = (cp: number) => ({ ...index(result, cp), lua: `result["${cp}"]` });

export const collectionsCases = [
  ...userMappings(),
  probe("UserList.copy", array(field(copy, "data"), field(d, "data")), [
    assign("bucket", col("UserList", array(1, 2))),
    assign("clone", method(d, "copy")),
    step(method(copy, "append", 3)),
    step(method(d, "append", 99))
  ]),
  userList("sort"),
  probe(
    "UserList.sort",
    array(xs, field(d, "data"), result),
    [
      assign("bucket", col("UserList", array(-2, 3, 2, -3, 1))),
      assign("xs", field(d, "data")),
      assign("result", method(d, "sort", reverseByMagnitude))
    ],
    "user-list-stable-reverse-key"
  ),
  userList("append", 3),
  userList("extend", array(1, 9)),
  userList("insert", -1, 8),
  userList("pop", -2),
  userList("remove", 4),
  userList("index", 4, 1),
  userList("count", 4),
  userList("reverse"),
  userList("clear"),
  ...userStringPredicates(),
  userString("capitalize", "ǆELTA ΣΟΣ", true),
  userString("casefold", "Straße ẞ Σς ﬃ İ", true),
  userString("title", "ǆELTA foo-BAR σΟΣ", true),
  userString("swapcase", "ΑΒΓ ΣΟΣ ßéZ!", true),
  probe(
    "UserString.encode",
    array(
      asList(method(d, "encode", "utf-8")),
      asList(method(d, "encode", "ascii", "replace"))
    ),
    [assign("bucket", col("UserString", "café 🦉"))]
  ),
  userString("format", "{{{1}}} {0:04d}", false, 37, "id"),
  userString("format_map", "{name}-{n:03d}", false, fields),
  probe(
    "UserString.maketrans",
    array(translated(97), translated(129417), translated(33)),
    [assign("bucket", col("UserString", "")), assign("result", translation)]
  ),
  userString("translate", "a🦉-!a", true, translation),
  userString("center", "🦉A", true, 7, "."),
  userString("count", "café café", false, col("UserString", "é"), 2),
  userString("endswith", "a🦉bc", false, "🦉b", 0, -1),
  userString("expandtabs", "x\ty\nxyz\t!", true, 4),
  userString("find", "🦉aba", false, "a", 2),
  userString("index", "abcdabc", false, "bc", 3),
  userString("join", " / ", false, array("a", "b", "c")),
  userString("ljust", "Hi", true, 5, "!"),
  userString("lstrip", "xyxabcxy", true, "xy"),
  userString("partition", "a--b--c", false, "--"),
  userString("removeprefix", "p:p:rest", true, col("UserString", "p:")),
  userString("removesuffix", "demo.txt.txt", true, ".txt"),
  userString("replace", "ab-ab-ab", true, "ab", col("UserString", "X"), 2),
  userString("rfind", "abcabcabc", false, col("UserString", "abc"), 0, -1),
  userString("rindex", "🦉abcabc", false, "bc"),
  userString("rjust", "abc", true, 7, "+"),
  userString("rpartition", "a--b--c", false, "--"),
  userString("rsplit", "a--b--c", false, "--", 1),
  userString("rstrip", "xyxabcxy", true, "xy"),
  userString("split", "one   two three", false, null, 1),
  userString("splitlines", "a\nb\r\nc\rd", false, true),
  userString("startswith", "préfixe", false, "é", 2),
  userString("zfill", "-83", true, 6),
  ...["upper", "lower", "strip"].map((k) =>
    probe("UserString." + k, array(field(method(d, k), "data"), field(d, "data")), [
      assign("bucket", col("UserString", "  Café ZIRAN  "))
    ])
  ),
  ...["append", "appendleft"].map((k) => queue(k, 7)),
  ...["extend", "extendleft"].map((k) => queue(k, array(5, 6, 7))),
  ...["reverse", "clear", "maxlen", "copy", "pop", "popleft"].map((k) => queue(k)),
  queue("insert", -1, 5),
  queue("remove", 1),
  queue("index", 1, -3),
  queue("count", 1),
  ...["Counter", "OrderedDict", "defaultdict"].flatMap(mapping),
  probe("Counter.elements", list(method(d, "elements")), [
    assign("bucket", counter),
    step(method(d, "subtract", "bcdd"))
  ]),
  probe("Counter.most_common", method(col("Counter", "bdaaabdd"), "most_common", 2)),
  probe("Counter.subtract", items(d), [
    assign("bucket", counter),
    step(method(d, "subtract", col("Counter", "cddd")))
  ]),
  probe("Counter.total", method(d, "total"), [
    assign("bucket", counter),
    step(method(d, "subtract", "add"))
  ]),
  probe("OrderedDict.move_to_end", items(d), [
    assign("bucket", ordered),
    step(method(d, "move_to_end", "c", false))
  ]),
  probe("defaultdict", array(result, items(d)), [
    assign("bucket", col("defaultdict", factory)),
    assign("result", method(d, "__getitem__", "new"))
  ]),
  probe(
    "defaultdict.default_factory",
    invoke(field(col("defaultdict", factory), "default_factory"))
  ),
  probe(
    "ChainMap",
    array(
      method(d, "get", "a"),
      method(d, "get", "d"),
      method(first, "get", "b"),
      method(second, "get", "b"),
      list(method(d, "keys"))
    ),
    [
      assign("first", ordered),
      assign(
        "second",
        col("OrderedDict", array(array("a", 4), array("b", 5), array("d", 7)))
      ),
      assign("bucket", col("ChainMap", first, second)),
      step(method(d, "__setitem__", "b", 9))
    ]
  ),
  probe("UserDict", items(d), [
    assign("bucket", col("UserDict", pairs)),
    step(method(d, "update", array(array("b", 4), array("x", 12))))
  ]),
  probe("UserList", field(d, "data"), [
    assign("bucket", col("UserList", array(3, 4, 5))),
    step(method(d, "insert", 1, 8)),
    step(method(d, "reverse"))
  ]),
  probe(
    "UserString",
    array(
      field(method(d, "upper"), "data"),
      field(method(d, "__getitem__", -1), "data")
    ),
    [assign("bucket", col("UserString", "Cabin"))]
  ),
  heapOp("heappush", 0),
  heapOp("heappop"),
  heapOp("heappushpop", 5),
  heapOp("heapreplace", 8),
  ...["nlargest", "nsmallest"].map((k) =>
    probe("heapq." + k, heap(k, 3, array(-4, 4, -2, 0, 5), key))
  ),
  probe(
    "heapq.merge",
    list(
      it(
        "islice",
        heap("merge", array(-1, 3, 6, 9), array(2, 3, 8), array(), it("count", 0, 4)),
        12
      )
    )
  ),
  probe(
    "heapq.merge",
    list(
      it("chain", heap("merge", array(-9, 5, -2), array(9, -6, 2), reverseByMagnitude))
    ),
    [],
    "merge-reverse-stable-key"
  ),
  probe(
    "bisect.bisect_right",
    array(
      ...[-2, -1, 0, 4].map((end) => bisect("bisect_right", array(1, 2, 3), 2, 0, end))
    ),
    [],
    "bisect-upper-bounds"
  ),
  ...["bisect", "bisect_right"].map((k) =>
    probe("bisect." + k, bisect(k, array(2, 3, 3, 3, 5), 3, 1, 4))
  ),
  probe(
    "bisect.bisect_left",
    bisect("bisect_left", array(-1, 2, -3, 4), -3, 0, 4, absKey),
    [],
    "bisect-key-on-existing-values"
  ),
  ...["insort", "insort_left", "insort_right"].map((k) =>
    probe("bisect." + k, xs, [
      assign("xs", array(-1, 2, 2, -4)),
      step(bisect(k, xs, -2, 0, 4, absKey))
    ])
  )
];
