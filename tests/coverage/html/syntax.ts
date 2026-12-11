import type { MarkupCase } from "./markup.ts";

export const syntax: MarkupCase[] = [];

function fragment(id: string, section: string, input: string, expected: string) {
  syntax.push({
    id,
    feature: `sections/syntax.html#${section}`,
    context: "div",
    input,
    expected
  });
}

function page(id: string, section: string, input: string, expected: string) {
  syntax.push({
    id,
    feature: `sections/${section}`,
    document: true,
    context: "",
    input,
    expected
  });
}

fragment(
  "syntax-element-kinds",
  "elements-2",
  "<br/><b/>X</b><template><input></template>",
  "<br><b>X</b><template><input></template>"
);
fragment(
  "syntax-start-tag-space",
  "start-tags",
  "<Em\tTITLE = 'x > y'\n>Hi",
  '<em title="x &gt; y">Hi</em>'
);
fragment("syntax-end-tag-space", "end-tags", "<i>A</I\f >B", "<i>A</i>B");
fragment(
  "syntax-attribute-forms",
  "attributes-2",
  `<input disabled name=test title='A&quot;B' value="&lt;x&gt;">`,
  '<input disabled="" name="test" title="A&quot;B" value="&lt;x&gt;">'
);
fragment(
  "syntax-optional-table-tags",
  "optional-tags",
  "<table><tr><td>A<td>B<tr><td>C</table>",
  "<table><tbody><tr><td>A</td><td>B</td></tr><tr><td>C</td></tr></tbody></table>"
);
fragment(
  "syntax-initial-line-feed",
  "element-restrictions",
  "<pre>\r\n\r\nx</pre><textarea>\n\ny</textarea>",
  "<pre>\nx</pre><textarea>\ny</textarea>"
);
fragment(
  "syntax-rcdata-boundary",
  "cdata-rcdata-restrictions",
  "<textarea>A</textarea-x>&amp;</TEXTAREA >B",
  "<textarea>A&lt;/textarea-x&gt;&amp;</textarea>B"
);
fragment(
  "syntax-literal-text",
  "text-2",
  "1 < 2 && 4 > 3\u00a0",
  "1 &lt; 2 &amp;&amp; 4 &gt; 3&nbsp;"
);
fragment("syntax-crlf-cr-lf", "newlines", "A\r\nB\rC\nD&#13;E", "A\nB\nC\nD\rE");
fragment(
  "syntax-escaped-references",
  "character-references",
  "&copy; &#169; &#xA9; &NotEqualTilde; &amp;lt;",
  "© © © ≂̸ &amp;lt;"
);
fragment(
  "syntax-literal-comment",
  "comments",
  "<!-- &amp; <b> -->A<!---->B",
  "<!-- &amp; <b> -->A<!---->B"
);
fragment(
  "syntax-instruction",
  "processing-instructions",
  "<?build   x?y?>A",
  "<?build x?y?>A"
);
page(
  "syntax-legacy-compat",
  "syntax.html#the-doctype",
  '<!DoCtYpE HTML SYSTEM "about:legacy-compat"><p>x',
  "<!DOCTYPE html><html><head></head><body><p>x</p></body></html>"
);
page(
  "syntax-explicit-structure",
  "syntax.html#syntax",
  "<!doctype html>\n<html lang=en><head><title>A&amp;B</title></head><body><p>Hi!</p></body></html>",
  '<!DOCTYPE html><html lang="en"><head><title>A&amp;B</title></head><body><p>Hi!</p></body></html>'
);
page(
  "parse-unexpected-table-markup",
  "parsing.html#unexpected-markup-in-tables",
  "<table>A<div>B</div>C<tr><td>D</table>E",
  "<html><head></head><body>A<div>B</div>C<table><tbody><tr><td>D</td></tr></tbody></table>E</body></html>"
);
page(
  "parse-after-after-body",
  "parsing.html#parsing-main-inhtml",
  "<body>A</body></html><!--tail-->B",
  "<html><head></head><body>AB</body></html><!--tail-->"
);
page(
  "parse-text-mode-restore",
  "parsing.html#parsing-main-incdata",
  "<head><title>A&amp;B</title><meta name=x><body>C",
  '<html><head><title>A&amp;B</title><meta name="x"></head><body>C</body></html>'
);
page(
  "parse-text-only-elements",
  "parsing.html#parsing-elements-that-contain-only-text",
  "<style>&copy;</style><title>&copy;</title>body",
  "<html><head><style>&copy;</style><title>©</title></head><body>body</body></html>"
);
page(
  "parse-form-pointer",
  "parsing.html#the-element-pointers",
  "<form id=a><div><form id=b>x</form>y<form id=c>z",
  '<html><head></head><body><form id="a"><div>xy<form id="c">z</form></div></form></body></html>'
);
page(
  "parse-stack-scope",
  "parsing.html#the-stack-of-open-elements",
  "<section><div><p>x</section>y",
  "<html><head></head><body><section><div><p>x</p></div></section>y</body></html>"
);
page(
  "parse-head-body-transitions",
  "parsing.html#the-insertion-mode",
  "<title>One</title></head><meta name=two><body>A</body>B",
  '<html><head><title>One</title><meta name="two"></head><body>AB</body></html>'
);
page(
  "parse-recover-duplicate",
  "parsing.html#parse-errors",
  "<main ID=one id=two>A</br>B</main>",
  '<html><head></head><body><main id="one">A<br>B</main></body></html>'
);
page(
  "parse-close-eof",
  "parsing.html#the-end",
  "<table><tr><td><b>end",
  "<html><head></head><body><table><tbody><tr><td><b>end</b></td></tr></tbody></table></body></html>"
);
page(
  "parse-byte-order-mark",
  "parsing.html#the-input-byte-stream",
  "\ufeff<p>日本語\ufeff🌲",
  "<html><head></head><body><p>日本語\ufeff🌲</p></body></html>"
);
