import {
  array,
  assign,
  index,
  method,
  field,
  moduleCall,
  probe,
  variable,
  type Expr
} from "./expressions.ts";

const up = moduleCall("up"),
  st = moduleCall("st");
const test = (name: string, result: Expr) => probe(`urllib.parse.${name}`, result);
const url = "https://example.org/a;b/c;d?q#top";
const bytes = (s: string) =>
  st("pack", `${s.length}B`, ...Array.from(s, (c) => c.charCodeAt(0)));
const components: [string, string[]][] = [
  ["ParseResult", ["https", "example.org", "/a", "b", "c", "d"]],
  ["SplitResult", ["https", "example.org", "/a;b", "c", "d"]],
  ["DefragResult", ["https://example.org/a;b?c", "d"]]
];

const resultMembers = (name: string, binary: boolean) => {
  const defrag = name === "DefragResult",
    parse = name === "ParseResult";
  const authority = "user:p@ss@EX.org:8080";
  const address = `https://${authority}/a${parse ? ";v" : ""}?q#end`;
  const parts = defrag
    ? { url: address.split("#")[0], fragment: "end" }
    : {
        scheme: "https",
        netloc: authority,
        path: "/a",
        ...(parse ? { params: "v" } : {}),
        query: "q",
        fragment: "end"
      };
  const result = variable("u");
  const setup = [
    assign(
      "u",
      up(
        name + (binary ? "Bytes" : ""),
        ...Object.values(parts).map((x) => (binary ? bytes(x) : x))
      )
    )
  ];
  const check = (key: string, expression: Expr) =>
    probe(`urllib.parse.${name}${binary ? "Bytes" : ""}.${key}`, expression, setup);
  const observe = (x: Expr, text: string) =>
    binary ? st("unpack", `${text.length}B`, x) : x;
  const needle = binary ? bytes("end") : "end";
  return [
    ...Object.entries({
      ...parts,
      ...(defrag ? {} : { username: "user", password: "p@ss", hostname: "ex.org" })
    }).map(([key, text]) => check(key, observe(field(result, key), text))),
    ...(defrag ? [] : [check("port", field(result, "port"))]),
    check("geturl", observe(method(result, "geturl"), address)),
    check("count", method(result, "count", needle)),
    check("index", method(result, "index", needle, -1)),
    binary
      ? check("decode", method(result, "decode"))
      : check("encode", st("unpack", "3B", field(method(result, "encode"), "fragment")))
  ];
};

export const urllibCases = [
  ...components.flatMap(([name, parts]) => {
    const raw = variable("raw");
    return [
      ...resultMembers(name, false),
      ...resultMembers(name, true),
      test(name, up(name, ...parts)),
      probe(
        `urllib.parse.${name}Bytes`,
        array(...parts.map((p, i) => st("unpack", `${p.length}B`, index(raw, i)))),
        [assign("raw", up(name + "Bytes", ...parts.map(bytes)))]
      )
    ];
  }),
  test("urlsplit", index(up("urlsplit", url), 2)),
  test(
    "urlunsplit",
    up("urlunsplit", array("https", "example.org", "index.html", "q=2", "ref"))
  ),
  test(
    "urlunparse",
    up("urlunparse", array("https", "example.org", "/p", "v", "q=2", "ref"))
  ),
  test("urldefrag", up("urldefrag", url)),
  test("quote_from_bytes", up("quote_from_bytes", st("pack", "4B", 255, 32, 0, 47))),
  test("unquote_to_bytes", st("unpack", "4B", up("unquote_to_bytes", "%FF%20%00/"))),
  test("quote_plus", up("quote_plus", "a b/c+d")),
  test("unquote", up("unquote", "caf%C3%A9%2B%20x")),
  test("unquote_plus", up("unquote_plus", "a+b%2Bc")),
  test("parse_qsl", up("parse_qsl", "a=1&a=2&b=&c", true)),
  test("urlencode", {
    ...up("urlencode", array(array("q", array("a b", "c+d")), array("tag", "/")), true),
    py: "urllib.parse.urlencode([('q', ['a b','c+d']), ('tag','/')], True)"
  })
];
