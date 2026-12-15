import {
  array,
  assign,
  index,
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

export const urllibCases = [
  ...components.flatMap(([name, parts]) => {
    const raw = variable("raw");
    return [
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
