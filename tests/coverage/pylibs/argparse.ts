import {
  array,
  assign,
  equal,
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
const formatterNames = [
  "HelpFormatter",
  "RawTextHelpFormatter",
  "RawDescriptionHelpFormatter",
  "ArgumentDefaultsHelpFormatter",
  "MetavarTypeHelpFormatter"
];
const formatterCases = formatterNames.map((name) => {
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

const fmt = variable("fmt");
const option = variable("option");
const flag = variable("flag");
const begin = (title: string) => step(method(fmt, "start_section", title));
const end = step(method(fmt, "end_section"));
const text = (message: string) => step(method(fmt, "add_text", message));
const formatterMethods = formatterNames.flatMap((name) => {
  const setup = [assign("fmt", ap(name, "build"))];
  const argumentsForHelp = [
    parser,
    assign(
      "option",
      method(
        p,
        "add_argument",
        "-n",
        "--number",
        kwargs({
          type: expr("int", '"int"', '"int"', '"int"'),
          default: 5,
          help: "line  one\nline two"
        })
      )
    ),
    assign(
      "flag",
      method(
        p,
        "add_argument",
        "--verbose",
        kwargs({ action: "store_true", help: "print details" })
      )
    )
  ];
  const render = (feature: string, steps: Expr[]) =>
    probe(`${name}.${feature}`, method(fmt, "format_help"), [...setup, ...steps]);
  return [
    render("add_text", [text("%(prog)s  input\n  file"), text("next  line")]),
    render("start_section", [
      begin("Files"),
      text("one  file"),
      begin("Names"),
      text("second\nline"),
      end,
      end
    ]),
    render("end_section", [
      begin("Skipped"),
      end,
      begin("Options"),
      text("in section"),
      end,
      text("outside")
    ]),
    render("add_usage", [
      ...argumentsForHelp,
      step(method(fmt, "add_usage", null, array(option, flag), array(), "run: "))
    ]),
    render("add_argument", [
      ...argumentsForHelp,
      begin("Input"),
      step(method(fmt, "add_argument", option)),
      end
    ]),
    render("add_arguments", [
      ...argumentsForHelp,
      begin("Arguments"),
      step(method(fmt, "add_arguments", array(option, flag))),
      end
    ]),
    render("format_help", [
      ...argumentsForHelp,
      step(method(fmt, "add_usage", "%(prog)s FILE", array(), array())),
      text("first  line\nsecond"),
      begin("Settings"),
      step(method(fmt, "add_argument", option)),
      end,
      text("done")
    ])
  ];
});
const exceptionCases = ["ArgumentError", "ArgumentTypeError"].flatMap((name) => {
  const err = variable("err");
  const init = assign(
    "err",
    name === "ArgumentError"
      ? ap(name, action, "not numeric")
      : ap(name, "invalid value")
  );
  const args = field(err, "args");
  return [
    probe(
      `${name}.args`,
      name === "ArgumentError"
        ? array(field(index(args, 0), "dest"), index(args, 1))
        : index(args, 0),
      [init]
    ),
    probe(`${name}.add_note`, field(err, "__notes__"), [
      init,
      step(method(err, "add_note", "first")),
      step(method(err, "add_note", "second"))
    ]),
    probe(`${name}.with_traceback`, equal(method(err, "with_traceback", null), err), [
      init
    ])
  ];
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
  ...formatterMethods,
  probe(
    "HelpFormatter.add_argument",
    method(fmt, "format_help"),
    [
      assign(
        "fmt",
        ap(
          "HelpFormatter",
          "sync",
          kwargs({ indent_increment: 4, max_help_position: 18, width: 48 })
        )
      ),
      parser,
      assign(
        "option",
        method(
          p,
          "add_argument",
          "--destination-folder",
          kwargs({ help: "keep this description" })
        )
      ),
      begin("Output"),
      step(method(fmt, "add_argument", option)),
      end
    ],
    "formatter-long-option"
  ),
  ...exceptionCases,
  probe("Action.format_usage", method(action, "format_usage")),
  probe(
    "BooleanOptionalAction.format_usage",
    method(ap("BooleanOptionalAction", array("-q", "--quiet"), "quiet"), "format_usage")
  ),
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
