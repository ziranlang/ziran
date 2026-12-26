import {
  array,
  assign,
  expr,
  field,
  index,
  list,
  member,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Expr
} from "./expressions.ts";

const re = moduleCall("re");
const p = re("compile", "(?P<word>[a-z]+)-([0-9]+)");
const sample = "--egg-42+end";
const m = method(p, "search", sample, 1, 9);
const named = re("search", "(?P<key>[a-z]+)=(?P<value>[0-9]+)", "x=235");
const digits = re("compile", "[0-9]+");
const scan = variable("scanner");
const twice = variable("twice");

function matches(feature: string, found: Expr) {
  const all = list(found);
  return probe(
    feature,
    array(method(index(twice, 0), "span"), method(index(twice, 1), "group", 0)),
    [assign("twice", all)]
  );
}

function typeCheck(name: string, x: Expr) {
  return probe(
    name,
    expr(
      `isinstance(${x.py}, re.${name})`,
      `${x.ts}.$type === re.${name}`,
      `${x.lua}["$type"] == re.${name}`,
      `zx_bool(zx_equal(zx_get(${x.c}, "$type"),re(${name})))`
    )
  );
}

const a = variable("cached");
const equal = (x: Expr, y: Expr) =>
  expr(
    `${x.py} is ${y.py}`,
    `${x.ts} === ${y.ts}`,
    `${x.lua} == ${y.lua}`,
    `zx_bool(zx_equal(${x.c},${y.c}))`
  );
const flags = member("re", "RegexFlag");
const mask = re("RegexFlag", 266);
export const reCases = [
  ...[
    "ASCII",
    "IGNORECASE",
    "LOCALE",
    "MULTILINE",
    "DOTALL",
    "UNICODE",
    "VERBOSE",
    "DEBUG"
  ].map((name) => {
    const x = field(flags, name);
    return probe("RegexFlag." + name, { ...x, py: `int(${x.py})` });
  }),
  ...["real", "imag", "numerator", "denominator"].map((name) =>
    probe("RegexFlag." + name, method(field(flags, name), "__get__", mask))
  ),
  ...["as_integer_ratio", "conjugate", "bit_count", "bit_length", "is_integer"].map(
    (name) => probe("RegexFlag." + name, method(flags, name, mask))
  ),
  probe("RegexFlag.from_bytes", {
    ...method(flags, "from_bytes", array(10, 1), "little"),
    py: 'int(re.RegexFlag.from_bytes([10,1],"little"))'
  }),
  probe(
    "RegexFlag.to_bytes",
    array(
      ...[0, 1].map((i) => {
        const x = method(flags, "to_bytes", mask, 2, "big");
        return index(x, i);
      })
    )
  ),
  ...["PatternError", "error"].flatMap((name) => {
    const err = variable("problem");
    const init = assign("problem", re(name, "bad", "x\ny", 2));
    return [
      probe(name + ".args", field(err, "args"), [init]),
      probe(name + ".add_note", field(err, "__notes__"), [
        init,
        step(method(err, "add_note", "first")),
        step(method(err, "add_note", "second"))
      ]),
      probe(name + ".with_traceback", equal(err, method(err, "with_traceback", null)), [
        init
      ])
    ];
  }),
  ...[
    "A",
    "ASCII",
    "I",
    "IGNORECASE",
    "L",
    "LOCALE",
    "M",
    "MULTILINE",
    "S",
    "DOTALL",
    "U",
    "UNICODE",
    "X",
    "VERBOSE",
    "NOFLAG"
  ].map((name) => {
    const flag = member("re", name);
    return probe(name, { ...flag, py: `int(${flag.py})` });
  }),
  probe("RegexFlag", { ...re("RegexFlag", 10), py: "int(re.RegexFlag(10))" }),
  typeCheck("Pattern", p),
  typeCheck("Match", m),
  probe("PatternError", field(re("PatternError", "bad group", "one\ntwo", 5), "colno")),
  probe("error", field(re("error", "bad group", "one\ntwo", 5), "lineno")),
  probe("purge", array(variable("hit"), equal(a, p)), [
    assign("cached", p),
    assign("hit", equal(a, p)),
    step(re("purge"))
  ]),
  matches("finditer", re("finditer", "[a-z]+", "1one2two")),
  matches("Pattern.finditer", method(digits, "finditer", "ab12 cd34")),
  probe("Pattern.pattern", field(p, "pattern")),
  probe("Pattern.groups", field(p, "groups")),
  probe("Pattern.flags", field(re("compile", "hello", member("re", "I")), "flags")),
  probe("Pattern.groupindex", {
    ...field(field(p, "groupindex"), "word"),
    py: `${p.py}.groupindex["word"]`
  }),
  probe("Pattern.match", method(method(p, "match", sample, 2), "groups")),
  probe(
    "Pattern.fullmatch",
    method(method(digits, "fullmatch", "ab123cd", 2, 5), "span")
  ),
  probe("Pattern.search", method(m, "span", 1)),
  probe(
    "Pattern.scanner",
    array(method(variable("one"), "group", 0), method(method(scan, "search"), "span")),
    [
      assign("scanner", method(digits, "scanner", "x42 y87")),
      assign("one", method(scan, "search"))
    ]
  ),
  probe("Pattern.split", method(digits, "split", "one1two23three", 1)),
  probe("Pattern.sub", method(digits, "sub", "X", "a1b22c333", 2)),
  probe("Pattern.subn", method(digits, "subn", "X", "a1b22c333")),
  ...["pos", "endpos", "lastindex", "string", "regs"].map((name) =>
    probe("Match." + name, field(m, name))
  ),
  probe("Match.lastgroup", field(named, "lastgroup")),
  probe("Match.re", field(field(m, "re"), "pattern")),
  probe("Match.expand", method(m, "expand", "\\2/\\1")),
  probe("Match.group", method(m, "group", "word")),
  probe("Match.groups", method(m, "groups")),
  probe(
    "Match.groupdict",
    array(
      ...["key", "value"].map((k) => ({
        ...field(method(named, "groupdict"), k),
        py: `${named.py}.groupdict()["${k}"]`
      }))
    )
  ),
  probe("Match.start", method(m, "start", 2)),
  probe("Match.end", method(m, "end", 1))
];
