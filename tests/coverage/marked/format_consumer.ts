import { print } from "ziran";
import { parseDocument, parseInline, renderHtml } from "./markdown-format.zx";
import { markdownLines, editableMarkdownLines, markdownNext } from "./markdown-ui.zx";

function check(actual: any, expected: any, name: string) {
  if (JSON.stringify(actual) !== JSON.stringify(expected)) {
    throw new Error(name + ": " + JSON.stringify(actual));
  }
}

const roundTrips: string[][] = [];

export function main() {
  for (const pair of roundTrips) {
    check(
      renderHtml(parseDocument(pair[0], { gfm: true })),
      pair[1],
      "neutral roundtrip: " + pair[0]
    );
  }
  const source = "# café 😀\n\nA **bold** [link][id].\n\n[id]: /target\n";
  const document = parseDocument(source);
  check(document.children[0].kind, "heading", "neutral heading");
  check(document.children[0].children[0].kind, "text", "inline children");
  check(document.references.id.href, "/target", "forward reference");
  check(
    renderHtml(document),
    '<h1>café 😀</h1>\n<p>A <strong>bold</strong> <a href="/target">link</a>.</p>\n',
    "document HTML"
  );
  document.children[0].children[0].text = "edited";
  check(
    renderHtml(document).slice(0, 17),
    "<h1>edited</h1>\n<",
    "editable neutral tree"
  );
  check(
    renderHtml(parseDocument("- a\n- b\n")),
    "<ul>\n<li>a</li>\n<li>b</li>\n</ul>\n",
    "list tree"
  );
  check(
    renderHtml(parseDocument("| a |\n| - |\n| b |\n", { gfm: true })),
    "<table>\n<thead>\n<tr>\n<th>a</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n<td>b</td>\n</tr>\n</tbody>\n</table>\n",
    "table tree"
  );
  check(parseInline("**x**")[0].kind, "strong", "neutral inline");
  const line = editableMarkdownLines("# 😀 **bold** and `x`")[0];
  check(line.kind, "heading", "editor heading");
  check([line.contentStart, line.contentEnd], [2, 21], "editor UTF16 bounds");
  check(line.syntax, [5, 7, 11, 13, 18, 19, 20, 21], "editor UTF16 syntax");
  check(
    line.spans.map((s: any) => [s.text, s.style]),
    [
      ["😀 ", "plain"],
      ["bold", "strong"],
      [" and ", "plain"],
      ["x", "code"]
    ],
    "editor spans"
  );
  check(
    markdownLines("```\nx\n```\n# after").map((l: any) => l.kind),
    ["code", "code", "code", "heading"],
    "fence state"
  );
  check(
    editableMarkdownLines("***x***")[0].syntax,
    [0, 3, 4, 7],
    "nested caret ranges"
  );
  const spaces = editableMarkdownLines("` x `")[0];
  check(spaces.spans[0].text, " x ", "editor preserves code spaces");
  const bracket = editableMarkdownLines("[a\\]b](url)")[0];
  check(bracket.spans.map((s: any) => s.text).join(""), "a]b", "escaped label");
  const first = markdownNext("**one**\n_two_");
  check(first.line.spans[0].style, "strong", "cursor first");
  check(
    markdownNext("**one**\n_two_", first.next).line.spans[0].style,
    "emphasis",
    "cursor resume"
  );
  print("Markdown document/UI consumers: passed");
}
