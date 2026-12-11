type Tree = {
  type: string;
  name?: string;
  publicId?: string;
  systemId?: string;
  data?: string;
  attributes?: Record<string, string>;
  eventHandlers?: Record<string, { type: string; target: "window" | "element" }>;
  children: Tree[];
  content?: Tree;
};

function element(name: string, children: Tree[] = [], attributes = {}): Tree {
  return { type: "element", name, attributes, children };
}

function text(data: string): Tree {
  return { type: "text", data, children: [] };
}

function comment(data: string): Tree {
  return { type: "comment", data, children: [] };
}

function instruction(name: string, data: string): Tree {
  return { type: "processing-instruction", name, data, children: [] };
}

function document(body: Tree[], head: Tree[] = []): Tree {
  return {
    type: "document",
    children: [element("html", [element("head", head), element("body", body)])]
  };
}

function template(children: Tree[], attributes = {}): Tree {
  return {
    ...element("template", [], attributes),
    content: { type: "document-fragment", children }
  };
}

export const documents = [
  ...parserCases(),
  ...handlerCases(),
  ...doctypes(),
  {
    id: "document-head-noscript-reprocess",
    feature: "sections/parsing.html#parsing-main-inheadnoscript",
    input: "<head><noscript> \n<!--x--><noscript></p><link href=x><p>Body",
    expected: document(
      [element("p", [text("Body")])],
      [
        element("noscript", [
          text(" \n"),
          comment("x"),
          element("link", [], { href: "x" })
        ])
      ]
    )
  },
  {
    id: "document-body-noscript-markup",
    feature: "sections/scripting.html#the-noscript-element",
    input: "<body><noscript><b>A&amp;B</b></noscript>C",
    expected: document([element("noscript", [element("b", [text("A&B")])]), text("C")])
  },
  {
    id: "document-plaintext-literal-end",
    feature: "sections/parsing.html#plaintext-state",
    input: "<p>before<plaintext>one\0&amp;</plaintext><b>two",
    expected: document([
      element("p", [text("before")]),
      element("plaintext", [text("one�&amp;</plaintext><b>two")])
    ])
  },
  {
    id: "document-selection-instruction-targets",
    feature: "sections/parsing.html#processing-instruction-open-state",
    input:
      "<select><selectedcontent></selectedcontent><?option data?><option><?script data?>A</select>",
    expected: document([
      element("select", [
        element("selectedcontent", [instruction("script", "data"), text("A")]),
        instruction("option", "data"),
        element("option", [instruction("script", "data"), text("A")])
      ])
    ])
  },
  {
    id: "document-template-detached-content",
    feature: "elements/template",
    input: "<template id=x><p>A</template><p>B",
    expected: document(
      [element("p", [text("B")])],
      [template([element("p", [text("A")])], { id: "x" })]
    )
  },
  {
    id: "document-template-nested-content",
    feature: "sections/scripting.html#the-template-element",
    input: "<div>A<template>B<template>C</template>D</template>E",
    expected: document([
      element("div", [
        text("A"),
        template([text("B"), template([text("C")]), text("D")]),
        text("E")
      ])
    ])
  },
  {
    id: "document-template-table-content",
    feature: "sections/parsing.html#parsing-main-intemplate",
    input: "<template><tr><td>A<td>B</template>",
    expected: document(
      [],
      [
        template([
          element("tr", [element("td", [text("A")]), element("td", [text("B")])])
        ])
      ]
    )
  },
  {
    id: "document-implied-structure",
    feature: "sections/parsing.html#the-initial-insertion-mode",
    input:
      "\ufeff  <!DOCTYPE HTML><!--before--><title>Example</title><main>Body</main>",
    expected: {
      type: "document",
      children: [
        { type: "doctype", name: "html", children: [] },
        comment("before"),
        ...document(
          [element("main", [text("Body")])],
          [element("title", [text("Example")])]
        ).children
      ]
    }
  },
  {
    id: "document-duplicate-attributes",
    feature: "sections/parsing.html#attribute-name-state",
    input: `<DIV ID='first' id="later" data-title='a>b' hidden>ok</DIV>`,
    expected: document([
      element("div", [text("ok")], { id: "first", "data-title": "a>b", hidden: "" })
    ])
  },
  {
    id: "document-rcdata-end-tag",
    feature: "sections/parsing.html#rcdata-end-tag-name-state",
    input: "<title>&lt;b> <b> </title-more> </TITLE><p>Contents",
    expected: document(
      [element("p", [text("Contents")])],
      [element("title", [text("<b> <b> </title-more> ")])]
    )
  },
  {
    id: "document-rawtext",
    feature: "sections/parsing.html#rawtext-state",
    input: `<style>p::before{content:"<b>&amp;"}</style><body><iframe><p>x</iframe>`,
    expected: document(
      [element("iframe", [text("<p>x")])],
      [element("style", [text(`p::before{content:"<b>&amp;"}`)])]
    )
  },
  {
    id: "document-newlines-and-textarea",
    feature: "sections/parsing.html#preprocessing-the-input-stream",
    input: "<textarea>\r\nfirst\rsecond\r\n&lt;</textarea><pre>\n\nnext</pre>",
    expected: document([
      element("textarea", [text("first\nsecond\n<")]),
      element("pre", [text("\nnext")])
    ])
  },
  {
    id: "document-optional-end-tags",
    feature: "sections/parsing.html#closing-elements-that-have-implied-end-tags",
    input: "<p>Before<ul><li>First<li>Second</ul><dl><dt>Term<dd>Meaning</dl>",
    expected: document([
      element("p", [text("Before")]),
      element("ul", [element("li", [text("First")]), element("li", [text("Second")])]),
      element("dl", [element("dt", [text("Term")]), element("dd", [text("Meaning")])])
    ])
  },
  {
    id: "document-table-sections",
    feature: "elements/tbody",
    input: "<table><tr><td>1<td>2<tr><th>3</table>",
    expected: document([
      element("table", [
        element("tbody", [
          element("tr", [element("td", [text("1")]), element("td", [text("2")])]),
          element("tr", [element("th", [text("3")])])
        ])
      ])
    ])
  },
  {
    id: "document-table-foster-parenting",
    feature: "sections/parsing.html#creating-and-inserting-nodes",
    input: "A<table>B<tr>C</tr>D</table>",
    expected: document([
      text("ABCD"),
      element("table", [element("tbody", [element("tr")])])
    ])
  },
  {
    id: "document-named-references",
    feature: "sections/named-characters.html#named-character-references",
    input:
      "<p>&notin; &CounterClockwiseContourIntegral; &NotEqualTilde; &amp;lt; &bogus;</p>",
    expected: document([element("p", [text("∉ ∳ ≂̸ &lt; &bogus;")])])
  },
  {
    id: "document-ambiguous-reference-in-attribute",
    feature: "sections/parsing.html#named-character-reference-state",
    input: `<p title="&notit; &amp= &amp;">&notit;</p>`,
    expected: document([element("p", [text("¬it;")], { title: "&notit; &amp= &" })])
  },
  {
    id: "document-numeric-references",
    feature: "sections/parsing.html#numeric-character-reference-end-state",
    input: "<p>&#x1F600; &#128; &#0; &#xD800; &#99999999999999; &#x;</p>",
    expected: document([element("p", [text("😀 € � � � &#x;")])])
  },
  {
    id: "document-processing-instruction",
    feature: "sections/parsing.html#processing-instruction-data-state",
    input: "<?Example   one?two\0 three?><p><?_task ready></p><?unfinished",
    expected: {
      type: "document",
      children: [
        instruction("Example", "one?two\0 three"),
        ...document([element("p", [instruction("_task", "ready")])]).children
      ]
    }
  },
  {
    id: "document-processing-instruction-invalid-target",
    feature: "sections/parsing.html#processing-instruction-target-state",
    input: "<?XmL version='1.0'?><?bad:target data?><?9invalid?><p>ok",
    expected: {
      type: "document",
      children: [
        comment("?XmL version='1.0'?"),
        comment("?bad:target data?"),
        comment("?9invalid?"),
        ...document([element("p", [text("ok")])]).children
      ]
    }
  },
  {
    id: "document-void-and-self-closing",
    feature: "sections/parsing.html#self-closing-start-tag-state",
    input: "<div/><img src='image.png'/>text<br/>tail</div>",
    expected: document([
      element("div", [
        element("img", [], { src: "image.png" }),
        text("text"),
        element("br"),
        text("tail")
      ])
    ])
  }
];

function parserCases() {
  const fixtures: { id: string; feature: string; input: string; expected: Tree }[] = [];
  const add = (id: string, section: string, input: string, expected: Tree) => {
    fixtures.push({ id, feature: `sections/parsing.html#${section}`, input, expected });
  };
  add(
    "nested-comment-recovery",
    "comment-less-than-sign-bang-dash-dash-state",
    "<p><!--a<!--b-->tail",
    document([element("p", [comment("a<!--b"), text("tail")])])
  );
  add(
    "instruction-skip-whitespace",
    "after-processing-instruction-target-state",
    "<p><?run  \r\n go?>",
    document([element("p", [instruction("run", "go")])])
  );
  add(
    "instruction-repeated-question",
    "processing-instruction-questionable-state",
    "<p><?step a??b??>tail",
    document([element("p", [instruction("step", "a??b?"), text("tail")])])
  );
  const paragraph = (data: string, attributes = {}) =>
    document([element("p", [text(data)], attributes)]);
  add(
    "data-null-and-literal-less-than",
    "data-state",
    "<p>a\0b < 3 &amp;</p>",
    paragraph("ab < 3 &")
  );
  add("start-tag-case-folding", "tag-open-state", "<P>ok</P>", paragraph("ok"));
  add(
    "tag-name-null-replacement",
    "tag-name-state",
    "<d\0v>x</d\0v>",
    document([element("d�v", [text("x")])])
  );
  add("empty-end-tag-ignored", "end-tag-open-state", "<p>a</>b</p>", paragraph("ab"));
  add(
    "attribute-leading-whitespace",
    "before-attribute-name-state",
    "<p \t\n title=ok>x",
    paragraph("x", { title: "ok" })
  );
  add(
    "attribute-whitespace-before-equals",
    "after-attribute-name-state",
    "<p title \t = 'ok'>x",
    paragraph("x", { title: "ok" })
  );
  add(
    "attribute-whitespace-before-value",
    "before-attribute-value-state",
    "<p title= \n \t'yes'>x",
    paragraph("x", { title: "yes" })
  );
  add(
    "attribute-double-quoted-delimiters",
    "attribute-value-(double-quoted)-state",
    '<p title="a> &quot;b&quot;">x',
    paragraph("x", { title: 'a> "b"' })
  );
  add(
    "attribute-single-quoted-delimiters",
    "attribute-value-(single-quoted)-state",
    "<p title='a> &apos;b&apos;'>x",
    paragraph("x", { title: "a> 'b'" })
  );
  add(
    "attribute-unquoted-reference",
    "attribute-value-(unquoted)-state",
    "<p title=a&amp;b id=c>x",
    paragraph("x", { title: "a&b", id: "c" })
  );
  add(
    "attribute-adjacent-quoted-values",
    "after-attribute-value-(quoted)-state",
    '<p title="a"id="b">x',
    paragraph("x", { title: "a", id: "b" })
  );
  add(
    "markup-declaration-comment",
    "markup-declaration-open-state",
    "<p><!--ok-->x",
    document([element("p", [comment("ok"), text("x")])])
  );
  add(
    "bogus-declaration-comment",
    "bogus-comment-state",
    "<p><!not-a-doctype>x",
    document([element("p", [comment("not-a-doctype"), text("x")])])
  );
  add(
    "comment-empty-start",
    "comment-start-state",
    "<p><!-->x",
    document([element("p", [comment(""), text("x")])])
  );
  add(
    "comment-empty-dash-start",
    "comment-start-dash-state",
    "<p><!--->x",
    document([element("p", [comment(""), text("x")])])
  );
  add(
    "comment-null-replacement",
    "comment-state",
    "<p><!--a\0b-->x",
    document([element("p", [comment("a�b"), text("x")])])
  );
  add(
    "comment-less-than-literal",
    "comment-less-than-sign-state",
    "<p><!--a<b-->x",
    document([element("p", [comment("a<b"), text("x")])])
  );
  add(
    "comment-less-than-bang",
    "comment-less-than-sign-bang-state",
    "<p><!--a<!b-->x",
    document([element("p", [comment("a<!b"), text("x")])])
  );
  add(
    "comment-less-than-bang-dash",
    "comment-less-than-sign-bang-dash-state",
    "<p><!--a<!-b-->x",
    document([element("p", [comment("a<!-b"), text("x")])])
  );
  add(
    "comment-end-dash-eof",
    "comment-end-dash-state",
    "<p><!--a-",
    document([element("p", [comment("a")])])
  );
  add(
    "comment-end-eof",
    "comment-end-state",
    "<p><!--a--",
    document([element("p", [comment("a")])])
  );
  add(
    "comment-end-bang",
    "comment-end-bang-state",
    "<p><!--a--!>x",
    document([element("p", [comment("a"), text("x")])])
  );
  add(
    "rcdata-reference-and-markup",
    "rcdata-state",
    "<textarea>&amp;<b>x</b></textarea>",
    document([element("textarea", [text("&<b>x</b>")])])
  );
  add(
    "rcdata-literal-less-than",
    "rcdata-less-than-sign-state",
    "<textarea>a< b</textarea>",
    document([element("textarea", [text("a< b")])])
  );
  add(
    "rcdata-incomplete-end-opener",
    "rcdata-end-tag-open-state",
    "<textarea>a</ b</textarea>",
    document([element("textarea", [text("a</ b")])])
  );
  add(
    "rawtext-less-than-literal",
    "rawtext-less-than-sign-state",
    "<style>a< b</style>",
    document([], [element("style", [text("a< b")])])
  );
  add(
    "rawtext-end-opener",
    "rawtext-end-tag-open-state",
    "<style>a</ b</style>",
    document([], [element("style", [text("a</ b")])])
  );
  add(
    "rawtext-nonmatching-end-name",
    "rawtext-end-tag-name-state",
    "<style>a</stylesheet>b</STYLE>",
    document([], [element("style", [text("a</stylesheet>b")])])
  );
  add(
    "script-data-literal-reference",
    "script-data-state",
    '<script>const a = "&amp;";</script>',
    document([], [element("script", [text('const a = "&amp;";')])])
  );
  add(
    "script-less-than",
    "script-data-less-than-sign-state",
    "<script>a < b</script>",
    document([], [element("script", [text("a < b")])])
  );
  add(
    "script-end-opener",
    "script-data-end-tag-open-state",
    "<script>a</ b</script>",
    document([], [element("script", [text("a</ b")])])
  );
  add(
    "script-nonmatching-end-name",
    "script-data-end-tag-name-state",
    "<script>a</scripture>b</SCRIPT>",
    document([], [element("script", [text("a</scripture>b")])])
  );
  add(
    "reference-literal-ampersand",
    "character-reference-state",
    "<p>& &? &amp;",
    paragraph("& &? &")
  );
  add(
    "reference-ambiguous-name",
    "ambiguous-ampersand-state",
    "<p>&unknown; &AnotherUnknown",
    paragraph("&unknown; &AnotherUnknown")
  );
  add(
    "reference-decimal-start",
    "numeric-character-reference-state",
    "<p>&#; &#65",
    paragraph("&#; A")
  );
  add(
    "reference-decimal-sequence",
    "decimal-character-reference-state",
    "<p>&#00065;&#66;",
    paragraph("AB")
  );
  add(
    "reference-hexadecimal-start",
    "hexadecimal-character-reference-start-state",
    "<p>&#x;&#X41;",
    paragraph("&#x;A")
  );
  add(
    "reference-hexadecimal-sequence",
    "hexadecimal-character-reference-state",
    "<p>&#x1f600;&#X0042;",
    paragraph("😀B")
  );
  const explicitRoot = document([element("p", [text("x")])]);
  explicitRoot.children[0].attributes = { lang: "en" };
  add(
    "before-html-explicit-root",
    "the-before-html-insertion-mode",
    '<html lang="en"><head></head><body><p>x</p></body></html>',
    explicitRoot
  );
  add(
    "before-head-title",
    "the-before-head-insertion-mode",
    "<html><title>Title</title><p>x",
    document([element("p", [text("x")])], [element("title", [text("Title")])])
  );
  add(
    "head-metadata",
    "parsing-main-inhead",
    '<head><meta charset="utf-8"><title>T</title></head><p>x',
    document(
      [element("p", [text("x")])],
      [element("meta", [], { charset: "utf-8" }), element("title", [text("T")])]
    )
  );
  add(
    "after-head-late-style",
    "the-after-head-insertion-mode",
    "<head></head><style>p{color:red}</style><body><p>x",
    document([element("p", [text("x")])], [element("style", [text("p{color:red}")])])
  );
  add(
    "body-duplicate-attributes",
    "parsing-main-inbody",
    '<body id="a"><body id="b" class="c"><p>x',
    (() => {
      const tree = paragraph("x");
      tree.children[0].children[1].attributes = { id: "a", class: "c" };
      return tree;
    })()
  );
  add(
    "after-body-comment",
    "parsing-main-afterbody",
    "<body><p>x</p></body><!--tail-->",
    {
      type: "document",
      children: [
        element("html", [
          element("head"),
          element("body", [element("p", [text("x")])]),
          comment("tail")
        ])
      ]
    }
  );
  add(
    "after-html-comment",
    "the-after-after-body-insertion-mode",
    "<p>x</p></html><!--tail-->",
    { type: "document", children: [...paragraph("x").children, comment("tail")] }
  );
  add(
    "table-direct-cell",
    "parsing-main-intable",
    "<table><td>x</table>",
    document([
      element("table", [
        element("tbody", [element("tr", [element("td", [text("x")])])])
      ])
    ])
  );
  add(
    "table-text-parenting",
    "parsing-main-intabletext",
    "<table>before<tr><td>x</td></tr>after</table>",
    document([
      text("beforeafter"),
      element("table", [
        element("tbody", [element("tr", [element("td", [text("x")])])])
      ])
    ])
  );
  add(
    "table-row-implied-end",
    "parsing-main-intbody",
    "<table><tbody><tr><td>1<tr><td>2</table>",
    document([
      element("table", [
        element("tbody", [
          element("tr", [element("td", [text("1")])]),
          element("tr", [element("td", [text("2")])])
        ])
      ])
    ])
  );
  add(
    "table-cell-implied-end",
    "parsing-main-intr",
    "<table><tr><td>1<td>2</table>",
    document([
      element("table", [
        element("tbody", [
          element("tr", [element("td", [text("1")]), element("td", [text("2")])])
        ])
      ])
    ])
  );
  add(
    "table-cell-block-content",
    "parsing-main-intd",
    "<table><tr><td><p>x</p></td></tr></table>",
    document([
      element("table", [
        element("tbody", [element("tr", [element("td", [element("p", [text("x")])])])])
      ])
    ])
  );
  add(
    "table-caption-content",
    "parsing-main-incaption",
    "<table><caption>Title</caption><tr><td>x</table>",
    document([
      element("table", [
        element("caption", [text("Title")]),
        element("tbody", [element("tr", [element("td", [text("x")])])])
      ])
    ])
  );
  add(
    "table-column-group",
    "parsing-main-incolgroup",
    "<table><col span=2><tr><td>x</table>",
    document([
      element("table", [
        element("colgroup", [element("col", [], { span: "2" })]),
        element("tbody", [element("tr", [element("td", [text("x")])])])
      ])
    ])
  );
  fixtures.push({
    id: "paragraph-block-closes",
    feature: "elements/p",
    input: "<p>one<div>two</div>three",
    expected: document([
      element("p", [text("one")]),
      element("div", [text("two")]),
      text("three")
    ])
  });
  fixtures.push({
    id: "list-item-implied-close",
    feature: "elements/li",
    input: "<ul><li>a<li>b</ul>",
    expected: document([
      element("ul", [element("li", [text("a")]), element("li", [text("b")])])
    ])
  });
  fixtures.push({
    id: "definition-term-closes",
    feature: "elements/dt",
    input: "<dl><dt>a<dd>b<dt>c</dl>",
    expected: document([
      element("dl", [
        element("dt", [text("a")]),
        element("dd", [text("b")]),
        element("dt", [text("c")])
      ])
    ])
  });
  fixtures.push({
    id: "definition-description-closes",
    feature: "elements/dd",
    input: "<dl><dd>a<dd>b</dl>",
    expected: document([
      element("dl", [element("dd", [text("a")]), element("dd", [text("b")])])
    ])
  });
  fixtures.push({
    id: "nested-button-repair",
    feature: "elements/button",
    input: "<button>a<button>b</button>",
    expected: document([element("button", [text("a")]), element("button", [text("b")])])
  });
  fixtures.push({
    id: "nested-form-ignored",
    feature: "elements/form",
    input: "<form id=a><form id=b><input></form>",
    expected: document([element("form", [element("input")], { id: "a" })])
  });
  fixtures.push({
    id: "option-implied-close",
    feature: "elements/option",
    input: "<select><option>a<option>b</select>",
    expected: document([
      element("select", [
        element("option", [text("a")]),
        element("option", [text("b")])
      ])
    ])
  });
  fixtures.push({
    id: "optgroup-implied-close",
    feature: "elements/optgroup",
    input: "<select><optgroup label=a><option>1<optgroup label=b><option>2</select>",
    expected: document([
      element("select", [
        element("optgroup", [element("option", [text("1")])], { label: "a" }),
        element("optgroup", [element("option", [text("2")])], { label: "b" })
      ])
    ])
  });
  fixtures.push({
    id: "select-input-closes-select",
    feature: "elements/select",
    input: "<select><option>a<input>",
    expected: document([
      element("select", [element("option", [text("a")])]),
      element("input")
    ])
  });
  fixtures.push({
    id: "textarea-initial-newline",
    feature: "elements/textarea",
    input: "<textarea>\n&amp;<b></textarea>",
    expected: document([element("textarea", [text("&<b>")])])
  });
  fixtures.push({
    id: "pre-single-initial-newline",
    feature: "elements/pre",
    input: "<pre>\n\ntext</pre>",
    expected: document([element("pre", [text("\ntext")])])
  });
  fixtures.push({
    id: "br-end-tag-as-start",
    feature: "elements/br",
    input: "<p>a</br>b",
    expected: document([element("p", [text("a"), element("br"), text("b")])])
  });
  fixtures.push({
    id: "image-is-void",
    feature: "elements/img",
    input: "<img src=a>tail",
    expected: document([element("img", [], { src: "a" }), text("tail")])
  });
  return fixtures;
}

function doctypes() {
  const fixtures: [string, string, string, string, string?, string?][] = [
    ["no-space", "doctype", "<!DOCTYPEhtml>", "html"],
    ["missing-name", "before-doctype-name", "<!DOCTYPE \t >", ""],
    ["fold-null", "doctype-name", "<!doctype Ht\0ML>", "ht�ml"],
    [
      "fold-keyword",
      "after-doctype-name",
      "<!doctype html pUbLiC 'Upper'>",
      "html",
      "Upper"
    ],
    [
      "unspaced-public",
      "after-doctype-public-keyword",
      `<!doctype html PUBLIC"a">`,
      "html",
      "a"
    ],
    [
      "empty-public",
      "before-doctype-public-identifier",
      "<!doctype html PUBLIC \n ''>",
      "html",
      ""
    ],
    [
      "public-null",
      "doctype-public-identifier-(double-quoted)",
      `<!doctype html PUBLIC "a\0b&amp;">`,
      "html",
      "a�b&amp;"
    ],
    [
      "public-abrupt",
      "doctype-public-identifier-(single-quoted)",
      "<!doctype html PUBLIC 'a>",
      "html",
      "a"
    ],
    [
      "adjacent-ids",
      "after-doctype-public-identifier",
      `<!doctype html PUBLIC 'x'"y">`,
      "html",
      "x",
      "y"
    ],
    [
      "both-ids",
      "between-doctype-public-and-system-identifiers",
      `<!doctype html PUBLIC "a" \t 'b'>`,
      "html",
      "a",
      "b"
    ],
    [
      "unspaced-system",
      "after-doctype-system-keyword",
      "<!doctype html SYSTEM'abc'>",
      "html",
      undefined,
      "abc"
    ],
    [
      "empty-system",
      "before-doctype-system-identifier",
      `<!doctype html SyStEm  "">`,
      "html",
      undefined,
      ""
    ],
    [
      "system-abrupt",
      "doctype-system-identifier-(double-quoted)",
      `<!doctype html SYSTEM "x>`,
      "html",
      undefined,
      "x"
    ],
    [
      "system-null",
      "doctype-system-identifier-(single-quoted)",
      "<!doctype html SYSTEM 'a\0B'>",
      "html",
      undefined,
      "a�B"
    ],
    [
      "system-junk",
      "after-doctype-system-identifier",
      `<!doctype html SYSTEM 'x' junk ">`,
      "html",
      undefined,
      "x"
    ],
    ["bogus-quote", "bogus-doctype", `<!doctype html UNEXPECTED ">`, "html"],
    [
      "public-unquoted",
      "before-doctype-public-identifier",
      `<!doctype html PUBLIC x 'ignored'>`,
      "html"
    ],
    [
      "system-unquoted",
      "before-doctype-system-identifier",
      `<!doctype html SYSTEM x 'ignored'>`,
      "html"
    ]
  ];
  return fixtures.map(([id, state, declaration, name, publicId, systemId]) => {
    const node: Tree = { type: "doctype", name, children: [] };
    if (publicId !== undefined) {
      node.publicId = publicId;
    }
    if (systemId !== undefined) {
      node.systemId = systemId;
    }
    const expected = document([element("p", [text("after")])]);
    expected.children.unshift(node);
    return {
      id: `doctype-${id}`,
      feature: `sections/parsing.html#${state}-state`,
      input: declaration + "<p>after",
      expected
    };
  });
}

// Both elements carry the same declaration. Only a body may expose the
// Window-only handlers, and some global handlers have a different target there.
function handlerCases() {
  const global = `onauxclick onbeforeinput onbeforematch onbeforetoggle onblur
    oncancel oncanplay oncanplaythrough onchange onclick onclose oncommand
    oncontextlost oncontextmenu oncontextrestored oncopy oncuechange oncut
    ondblclick ondrag ondragend ondragenter ondragleave ondragover ondragstart
    ondrop ondurationchange onemptied onended onerror onfocus onformdata
    oninput oninvalid onkeydown onkeypress onkeyup onload onloadeddata
    onloadedmetadata onloadstart onmousedown onmouseenter onmouseleave onmousemove
    onmouseout onmouseover onmouseup onpaste onpause onplay onplaying onprogress
    onratechange onreset onresize onscroll onscrollend onsecuritypolicyviolation
    onseeked onseeking onselect onslotchange onstalled onsubmit onsuspend
    ontimeupdate ontoggle onvolumechange onwaiting onwheel`.split(/\s+/);
  const windowOnly = `onafterprint onbeforeprint onbeforeunload onhashchange
    onlanguagechange onmessage onmessageerror onoffline ononline onpagehide
    onpagereveal onpageshow onpageswap onpopstate onrejectionhandled onstorage
    onunhandledrejection onunload`.split(/\s+/);
  const mirrored = ["onblur", "onerror", "onfocus", "onload", "onresize", "onscroll"];
  const cases = [...global, ...windowOnly].map((name) => {
    const type = name.slice(2);
    const onlyBody = windowOnly.includes(name);
    const child = element("div", [], { [name]: "return 1 < 2" });
    if (!onlyBody) {
      child.eventHandlers = { [name]: { type, target: "element" } };
    }
    const expected = document([child]);
    const body = expected.children[0].children[1];
    body.attributes = { [name]: "return 'a&b'" };
    body.eventHandlers = {
      [name]: {
        type,
        target: onlyBody || mirrored.includes(name) ? "window" : "element"
      }
    };
    return {
      id: `handler-content-${name}`,
      feature: `handlers/${onlyBody ? "body" : "HTML elements"}/${name}`,
      input: `<body ${name.toUpperCase()}="return 'a&amp;b'" ${name}="ignored()"><div ${name}="return 1 &lt; 2"></div>`,
      expected
    };
  });
  const child = element("div", [], {
    on: "",
    onclicked: "x",
    onvisibilitychange: "y",
    "data-onclick": "z",
    onclick: ""
  });
  child.eventHandlers = { onclick: { type: "click", target: "element" } };
  cases.push({
    id: "handler-empty-and-unrecognized",
    feature: "sections/webappapis.html#event-handler-attributes",
    input: "<div on onclicked=x onvisibilitychange=y data-onclick=z onclick>",
    expected: document([child])
  });
  const animation = element("div", [], {
    onwebkitanimationend: "done()",
    onabort: "stop()"
  });
  animation.eventHandlers = {
    onwebkitanimationend: { type: "webkitAnimationEnd", target: "element" },
    onabort: { type: "abort", target: "element" }
  };
  cases.push({
    id: "handler-case-sensitive-event-type",
    feature:
      "sections/webappapis.html#event-handlers-on-elements,-document-objects,-and-window-objects",
    input: '<div onWebkitAnimationEnd="done()" onabort="stop()">',
    expected: document([animation])
  });
  return cases;
}
