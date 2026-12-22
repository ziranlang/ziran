import {
  array,
  assign,
  expr,
  field,
  index,
  invoke,
  member,
  method,
  moduleCall,
  probe,
  step,
  value,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";

// Python takes keyword arguments. The other bindings accept one options record.
function kwargs(fields: Record<string, Arg>) {
  const entries = Object.entries(fields).map(([k, v]) => [k, value(v)] as const);
  return expr(
    entries.map(([k, x]) => `${k}=${x.py}`).join(", "),
    `{${entries.map(([k, x]) => `${k}: ${x.ts}`).join(", ")}}`,
    `table.torecord({${entries.map(([k, x]) => `${k}=${x.lua}`).join(", ")}})`,
    `zx_props(${entries.map(([k, x]) => `"${k}", ${x.c}`).join(", ")})`
  );
}

const ap = moduleCall("ap");
const p = variable("p");
const parser = assign("p", ap("ArgumentParser", kwargs({ prog: "build" })));
const spec = (...args: Arg[]) => step(method(p, "add_argument", ...args));
const parse = (...args: Arg[]) => method(p, "parse_args", array(...args));
const toggle = kwargs({ action: member("ap", "BooleanOptionalAction") });
const mode = spec("--mode", kwargs({ default: "fast" }));
const names = array("-n", "--number");
const action = ap("Action", names, "number");
const formatterCases = [
  "HelpFormatter",
  "RawTextHelpFormatter",
  "RawDescriptionHelpFormatter",
  "ArgumentDefaultsHelpFormatter",
  "MetavarTypeHelpFormatter"
].map((name) => {
  const opts = kwargs({
    prog: "build",
    description: "first  line\nsecond",
    formatter_class: member("ap", name)
  });
  return probe(name, method(p, "format_help"), [
    assign("p", ap("ArgumentParser", opts)),
    spec(
      "-n",
      "--number",
      kwargs({
        type: expr("int", '"int"', '"int"', '"int"'),
        help: "set  the\ncount",
        default: 5
      })
    )
  ]);
});

function exitProbe(name: string, argument: Arg) {
  const call = method(p, name, argument);
  return probe(
    "ArgumentParser." + name,
    expr("status", "status", "failure.code", 'zx_get(zx_get(result,1),"code")'),
    [
      parser,
      expr(
        `try:\n        ${call.py}\n    except SystemExit as failure:\n        status = failure.code`,
        `let status = -1; try { ${call.ts}; } catch (failure: any) { status = failure.code; }`,
        `local ok, failure = pcall(p.${name}, ${value(argument).lua})`,
        `Value result=zxv_protect(zx_call(fn(partial), zx_get(p,"${name}"), ${value(argument).c}));`
      )
    ]
  );
}

const group = variable("group");
const addOption = step(
  method(group, "add_argument", "--quiet", kwargs({ action: "store_true" }))
);
const stream = variable("stream");
const error = (e: Expr) => ({ ...field(e, "message"), py: `str(${e.py})` });
const mixed = [parser, spec("files", kwargs({ nargs: "+" })), spec("--mode")];
const file = variable("file");
export const argparseCases = [
  ...["ONE_OR_MORE", "OPTIONAL", "PARSER", "REMAINDER", "SUPPRESS", "ZERO_OR_MORE"].map(
    (k) => probe(k, member("ap", k))
  ),
  ...formatterCases,
  probe("ArgumentParser", field(p, "prog"), [parser]),
  probe("Namespace", field(ap("Namespace", kwargs({ level: 12 })), "level")),
  probe("Action", array(field(action, "option_strings"), field(action, "dest"))),
  probe("ArgumentError", error(ap("ArgumentError", action, "wrong"))),
  probe("ArgumentTypeError", error(ap("ArgumentTypeError", "invalid port"))),
  probe(
    "BooleanOptionalAction",
    array(field(parse("--fast"), "fast"), field(parse("--no-fast"), "fast")),
    [parser, spec("--fast", toggle)]
  ),
  probe("FileType", field(file, "closed"), [
    assign("file", invoke(ap("FileType", "w"), "argument-file.txt")),
    step(method(file, "write", "text")),
    step(method(file, "close"))
  ]),
  probe(
    "ArgumentParser.add_argument",
    field(method(p, "add_argument", "-s", "--sample-rate"), "dest"),
    [parser]
  ),
  probe("ArgumentParser.add_argument_group", method(p, "format_help"), [
    parser,
    assign("group", method(p, "add_argument_group", "output")),
    addOption
  ]),
  probe("ArgumentParser.add_mutually_exclusive_group", method(p, "format_usage"), [
    parser,
    assign("group", method(p, "add_mutually_exclusive_group")),
    addOption,
    step(method(group, "add_argument", "--loud", kwargs({ action: "store_true" })))
  ]),
  probe(
    "ArgumentParser.convert_arg_line_to_args",
    method(p, "convert_arg_line_to_args", "one two"),
    [parser]
  ),
  probe("ArgumentParser.get_default", method(p, "get_default", "mode"), [parser, mode]),
  probe(
    "ArgumentParser.set_defaults",
    array(field(parse(), "mode"), field(parse(), "jobs")),
    [parser, mode, step(method(p, "set_defaults", kwargs({ mode: "slow", jobs: 3 })))]
  ),
  probe("ArgumentParser.format_usage", method(p, "format_usage"), [
    parser,
    spec("source"),
    mode
  ]),
  probe("ArgumentParser.format_help", method(p, "format_help"), [
    parser,
    spec("source", kwargs({ help: "source file" })),
    mode
  ]),
  ...["print_usage", "print_help"].map((name) =>
    probe("ArgumentParser." + name, method(stream, "getvalue"), [
      parser,
      mode,
      assign("stream", invoke(member("streams", "StringIO"))),
      step(method(p, name, stream))
    ])
  ),
  probe(
    "ArgumentParser.parse_intermixed_args",
    field(
      method(p, "parse_intermixed_args", array("a", "--mode", "fast", "b")),
      "files"
    ),
    mixed
  ),
  probe(
    "ArgumentParser.parse_known_intermixed_args",
    array(field(index(variable("result"), 0), "files"), index(variable("result"), 1)),
    [
      ...mixed,
      assign(
        "result",
        method(
          p,
          "parse_known_intermixed_args",
          array("a", "--mode", "slow", "b", "--extra")
        )
      )
    ]
  ),
  probe("ArgumentParser.register", field(parse("--jobs", "42"), "jobs"), [
    parser,
    step(
      method(
        p,
        "register",
        "type",
        "integer",
        expr("int", "Number", "tonumber", '"int"')
      )
    ),
    spec("--jobs", kwargs({ type: "integer" }))
  ]),
  probe(
    "ArgumentParser.parse_args",
    array(
      field(variable("flags"), "verbose"),
      field(variable("flags"), "number"),
      field(variable("flags"), "files"),
      field(variable("flags"), "pair")
    ),
    [
      parser,
      spec("-v", "--verbose", kwargs({ action: "count" })),
      spec(
        "-n",
        "--number",
        kwargs({ type: expr("int", "Number", "tonumber", '"int"') })
      ),
      spec("--files", kwargs({ action: "extend", nargs: "+" })),
      spec("--pair", kwargs({ action: "append", nargs: 2 })),
      assign(
        "flags",
        parse(
          "-vvn42",
          "--fil",
          "a",
          "b",
          "--pair",
          "red",
          "green",
          "--files",
          "c",
          "--pair",
          "blue",
          "grey"
        )
      )
    ],
    "parse-grouped-options"
  ),
  exitProbe("error", "bad input"),
  exitProbe("exit", 7)
];
