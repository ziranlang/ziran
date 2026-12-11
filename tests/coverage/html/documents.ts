type Tree = {
  type: string;
  name?: string;
  data?: string;
  attributes?: Record<string, string>;
  children: Tree[];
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

export const documents = [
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
