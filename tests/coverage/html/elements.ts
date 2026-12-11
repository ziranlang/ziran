import type { MarkupCase } from "./markup.ts";

// These are tree construction and serialization assertions. Each group shares
// an HTML parsing rule, not an assumption that the tag has a particular UI.
export const elements: MarkupCase[] = [];

function check(name: string, input: string, expected: string, context = "div") {
  elements.push({
    id: `element-${name}`,
    feature: `elements/${name}`,
    context,
    input,
    expected
  });
}

function page(name: string, input: string, expected: string) {
  elements.push({
    id: `element-${name}`,
    feature: `elements/${name}`,
    context: "",
    document: true,
    input,
    expected
  });
}

// Paragraphs close before these start tags. Inline formatting instead remains
// active and must be reconstructed when a later paragraph starts.
for (const name of [
  "address",
  "article",
  "aside",
  "blockquote",
  "details",
  "dialog",
  "div",
  "dl",
  "fieldset",
  "figcaption",
  "figure",
  "footer",
  "header",
  "hgroup",
  "main",
  "menu",
  "nav",
  "ol",
  "search",
  "section",
  "summary",
  "ul"
]) {
  check(name, `<p>A<${name}>B</${name}>C`, `<p>A</p><${name}>B</${name}>C`);
}
for (const name of ["b", "code", "em", "i", "s", "small", "strong", "u"]) {
  check(
    name,
    `<p><${name} lang=fr>A<p>B</${name}>C`,
    `<p><${name} lang="fr">A</${name}></p><p><${name} lang="fr">B</${name}>C</p>`
  );
}
for (const name of [
  "abbr",
  "bdi",
  "bdo",
  "cite",
  "data",
  "del",
  "dfn",
  "ins",
  "kbd",
  "mark",
  "q",
  "samp",
  "span",
  "sub",
  "sup",
  "time",
  "var"
]) {
  check(
    name,
    `<p>A<${name.toUpperCase()}>B&amp;C<p>D`,
    `<p>A<${name}>B&amp;C</${name}></p><p>D</p>`
  );
}
for (const name of ["h1", "h2", "h3", "h4", "h5", "h6"]) {
  const next = name === "h6" ? "h1" : "h6";
  check(
    name,
    `<p>A<${name}>B<${next}>C</${name}>D`,
    `<p>A</p><${name}>B</${name}><${next}>C</${next}>D`
  );
}
check("a", "<a href=/one>A<a href=/two>B", '<a href="/one">A</a><a href="/two">B</a>');
check("hr", "<p>A<hr>B", "<p>A</p><hr>B");
check("wbr", "<p>ab<wbr/>cd</wbr>ef", "<p>ab<wbr>cdef</p>");
check(
  "input",
  "<select><option>A<input disabled>B",
  '<select><option>A</option></select><input disabled="">B'
);
check(
  "label",
  "<label>Name<input name=n> (required)</label>",
  '<label>Name<input name="n"> (required)</label>'
);
check(
  "legend",
  "<fieldset><legend>Title</legend><input>",
  "<fieldset><legend>Title</legend><input></fieldset>"
);
check(
  "output",
  "<form><output for='x y'>1 &lt; 2</form>",
  '<form><output for="x y">1 &lt; 2</output></form>'
);
check(
  "datalist",
  "<datalist><option>A<option>B</datalist>",
  "<datalist><option>A</option><option>B</option></datalist>"
);
page(
  "selectedcontent",
  "<select><button><selectedcontent></selectedcontent></button><option>A</select>",
  "<html><head></head><body><select><button><selectedcontent>A</selectedcontent></button><option>A</option></select></body></html>"
);
check("slot", "<slot name=title><b>A</b></slot>", '<slot name="title"><b>A</b></slot>');
check(
  "ruby",
  "<ruby>漢<rt>かん<rt>kan</ruby>",
  "<ruby>漢<rt>かん</rt><rt>kan</rt></ruby>"
);
check(
  "rp",
  "<ruby>字<rp>(<rt>ji<rp>)</ruby>",
  "<ruby>字<rp>(</rp><rt>ji</rt><rp>)</rp></ruby>"
);
check("rt", "<ruby>文<rt>wen<rp>!</ruby>", "<ruby>文<rt>wen</rt><rp>!</rp></ruby>");
check(
  "table",
  "<table>before<tr><td>A</table>after",
  "before<table><tbody><tr><td>A</td></tr></tbody></table>after"
);
check(
  "caption",
  "<caption>A<tr><td>B",
  "<caption>A</caption><tbody><tr><td>B</td></tr></tbody>",
  "table"
);
check("col", "<col span=2><col>", '<colgroup><col span="2"><col></colgroup>', "table");
check(
  "colgroup",
  "<colgroup><col><tbody>",
  "<colgroup><col></colgroup><tbody></tbody>",
  "table"
);
check("td", "<td>A<td>B", "<td>A</td><td>B</td>", "tr");
check("th", "<th scope=col>A<td>B", '<th scope="col">A</th><td>B</td>', "tr");
check(
  "thead",
  "<thead><tr><th>A<tbody><tr><td>B",
  "<thead><tr><th>A</th></tr></thead><tbody><tr><td>B</td></tr></tbody>",
  "table"
);
check(
  "tfoot",
  "<tr><td>A<tfoot><tr><td>B",
  "<tbody><tr><td>A</td></tr></tbody><tfoot><tr><td>B</td></tr></tfoot>",
  "table"
);
check("tr", "<tr><td>A<tr><td>B", "<tr><td>A</td></tr><tr><td>B</td></tr>", "tbody");
check(
  "audio",
  "<audio controls><source src=a.ogg>Text</audio>",
  '<audio controls=""><source src="a.ogg">Text</audio>'
);
check(
  "video",
  "<video muted><track default><p>A</video>",
  '<video muted=""><track default=""><p>A</p></video>'
);
check("track", "<track kind=captions>after", '<track kind="captions">after', "video");
check(
  "source",
  "<source srcset='a 2x'><img src=b>",
  '<source srcset="a 2x"><img src="b">',
  "picture"
);
check(
  "picture",
  "<picture><source srcset=a><image src=b></picture>",
  '<picture><source srcset="a"><img src="b"></picture>'
);
check(
  "map",
  "<map name=places><area href=#a><area href=#b></map>",
  '<map name="places"><area href="#a"><area href="#b"></map>'
);
check("area", "<area shape=default>text", '<area shape="default">text', "map");
check(
  "canvas",
  "<canvas width=10><b>Text</b></canvas>",
  '<canvas width="10"><b>Text</b></canvas>'
);
check("embed", "<embed src=movie>after", '<embed src="movie">after');
check("object", "<object><i>A</object>B", "<object><i>A</i></object>B");
check(
  "iframe",
  "<iframe><b>&amp;</IFRAME><p>tail",
  "<iframe><b>&amp;</iframe><p>tail</p>"
);
check(
  "script",
  "<script>1 < 2 && '&amp;'</ScRiPt>after",
  "<script>1 < 2 && '&amp;'</script>after"
);
check(
  "style",
  "<style>p > b { content: '&'; }</STYLE>after",
  "<style>p > b { content: '&'; }</style>after"
);
check("title", "<title>a <b> &copy;</TITLE>after", "<title>a &lt;b&gt; ©</title>after");
page(
  "html",
  "<html lang=en><html lang=fr dir=ltr>",
  '<html lang="en" dir="ltr"><head></head><body></body></html>'
);
page(
  "head",
  "<head id=a><head id=b><title>T</title>body",
  '<html><head id="a"><title>T</title></head><body>body</body></html>'
);
page(
  "body",
  "<body id=a>A<body id=b lang=fr>B",
  '<html><head></head><body id="a" lang="fr">AB</body></html>'
);
page(
  "base",
  "<base href=/docs/>text",
  '<html><head><base href="/docs/"></head><body>text</body></html>'
);
page(
  "link",
  "<head></head><link rel=icon>text",
  '<html><head><link rel="icon"></head><body>text</body></html>'
);
page(
  "meta",
  "<META CHARSET=UTF-8><p>text",
  '<html><head><meta charset="UTF-8"></head><body><p>text</p></body></html>'
);
page(
  "noscript",
  "<noscript><meta name=x><style>b{}</style></noscript>text",
  '<html><head><noscript><meta name="x"><style>b{}</style></noscript></head><body>text</body></html>'
);

function selection(
  id: string,
  feature: string,
  flags: string,
  options: string,
  displayed: string
) {
  const start = `<select${flags}><button><selectedcontent>`;
  const end = `</selectedcontent></button>${options}</select>`;
  elements.push({
    id: `selectedcontent-${id}`,
    feature,
    context: "",
    document: true,
    input: start + end,
    expected: `<html><head></head><body>${start}${displayed}${end}</body></html>`
  });
}

selection(
  "last-selected",
  "attributes/option/selected",
  "",
  '<option selected="">A</option><option selected="">B</option>',
  "B"
);
selection(
  "skip-disabled",
  "attributes/option/disabled",
  "",
  '<option disabled="">A</option><option>B</option>',
  "B"
);
selection(
  "skip-group",
  "attributes/optgroup/disabled",
  "",
  '<optgroup disabled=""><option>A</option></optgroup><option>B</option>',
  "B"
);
selection(
  "list-box",
  "attributes/select/size",
  ' size="3"',
  "<option>A</option><option>B</option>",
  ""
);
selection(
  "label-does-not-replace-content",
  "attributes/option/label",
  "",
  '<option label="Text"><b>A</b></option>',
  "<b>A</b>"
);
selection(
  "nested",
  "sections/form-elements.html#the-selectedcontent-element",
  "",
  '<option><span lang="ja"><b>字</b> &amp; B</span><!--end--></option>',
  '<span lang="ja"><b>字</b> &amp; B</span><!--end-->'
);
selection(
  "explicit-disabled",
  "sections/form-elements.html#the-option-element",
  "",
  '<option>A</option><option disabled="" selected="">B</option>',
  "B"
);
selection(
  "group",
  "sections/form-elements.html#the-optgroup-element",
  "",
  '<optgroup label="Choices"><option>A</option><option selected="">B</option></optgroup>',
  "B"
);
selection(
  "no-selection",
  "sections/form-elements.html#the-select-element",
  "",
  '<option disabled="">A</option>',
  ""
);
selection(
  "multiple",
  "attributes/select/multiple",
  ' multiple=""',
  '<option>A</option><option selected="">B</option>',
  '<option>A</option><option selected="">B</option>'
);
