import type { MarkupCase } from "./markup.ts";
import { elements } from "./elements.ts";

export const sections: MarkupCase[] = [];

// The element index and the corresponding element definition describe the
// same tree. Reuse only named element examples, with their exact expected DOM.
function definitions(chapter: string, tags: string) {
  for (const tag of tags.split(" ")) {
    const fixture = elements.find((c) => c.id === `element-${tag}`);
    if (!fixture) {
      throw Error(`No tree fixture for ${tag}`);
    }
    sections.push({
      ...fixture,
      id: `definition-${tag}`,
      feature: `sections/${chapter}.html#the-${tag}-element`
    });
  }
}

definitions(
  "grouping-content",
  "blockquote div dl figcaption figure hr main menu ol search ul"
);
definitions("sections", "address article aside body footer header hgroup nav section");
definitions(
  "text-level-semantics",
  "a abbr b bdi bdo cite code data dfn em i kbd mark q rp rt ruby s samp small span strong time u var wbr"
);
definitions("tables", "table caption col colgroup td th tr thead tfoot");
definitions("semantics", "html head title link base meta style");
definitions("iframe-embed-object", "iframe object embed");
definitions("image-maps", "map area");
definitions("embedded-content", "source picture");
definitions("edits", "ins del");
definitions("form-elements", "legend output datalist");
definitions("scripting", "script slot");

function trees(chapter: string, cases: [string, string, string, string?][]) {
  for (const [anchors, input, expected, context = "div"] of cases) {
    for (const anchor of anchors.split(" ")) {
      sections.push({
        id: `tree-${chapter}-${anchor}`,
        feature: `sections/${chapter}.html#${anchor}`,
        input,
        expected,
        context,
        document: context === ""
      });
    }
  }
}

trees("grouping-content", [
  [
    "the-p-element grouping-content",
    "<p>lead<ul><li>one<li>two</ul>end",
    "<p>lead</p><ul><li>one</li><li>two</li></ul>end"
  ],
  ["the-pre-element", "<pre>\r\n&amp;\rZ", "<pre>&amp;\nZ</pre>"],
  [
    "the-li-element",
    "<ol><li>one<ul><li>inner</ul><li>two",
    "<ol><li>one<ul><li>inner</li></ul></li><li>two</li></ol>"
  ],
  ["the-dt-element", "<dl><dt>A<dt>B<dd>C", "<dl><dt>A</dt><dt>B</dt><dd>C</dd></dl>"],
  [
    "the-dd-element",
    "<dl><dd><p>A<dd>B<dt>C",
    "<dl><dd><p>A</p></dd><dd>B</dd><dt>C</dt></dl>"
  ]
]);
trees("text-level-semantics", [
  ["the-br-element", "a</br>b<br/>c", "a<br>b<br>c"],
  [
    "the-sub-and-sup-elements",
    "<p>H<sub>2</sub>O<sup>+</sup><p>x",
    "<p>H<sub>2</sub>O<sup>+</sup></p><p>x</p>"
  ],
  [
    "usage-summary text-level-semantics",
    "<p>Press <kbd>Esc</kbd> to <em>exit<p>Now",
    "<p>Press <kbd>Esc</kbd> to <em>exit</em></p><p><em>Now</em></p>"
  ]
]);
trees("sections", [
  [
    "the-h1,-h2,-h3,-h4,-h5,-and-h6-elements",
    "<h2>A<h5>B</h1>C",
    "<h2>A</h2><h5>B</h5>C"
  ],
  [
    "article-or-section sections usage-summary-2",
    "<article><h1>Story</h1><p>A<section><h2>B</h2><p>C</article>",
    "<article><h1>Story</h1><p>A</p><section><h2>B</h2><p>C</p></section></article>"
  ],
  [
    "sample-outlines headings-and-outlines-2",
    "<h1>Book</h1><section><h2>Part</h2><aside><h3>Note</aside></section>",
    "<h1>Book</h1><section><h2>Part</h2><aside><h3>Note</h3></aside></section>"
  ]
]);
trees("edits", [
  ["edits edits-and-paragraphs", "<ins><p>A<p>B</ins>", "<ins><p>A</p><p>B</p></ins>"],
  [
    "edits-and-lists",
    "<ul><li><del>A</del><li><ins>B</ins>",
    "<ul><li><del>A</del></li><li><ins>B</ins></li></ul>"
  ],
  [
    "edits-and-tables",
    "<table><tr><td><del>A</del><td><ins>B</ins>",
    "<table><tbody><tr><td><del>A</del></td><td><ins>B</ins></td></tr></tbody></table>"
  ],
  [
    "attributes-common-to-ins-and-del-elements",
    "<DEL DATETIME=2026-01-02 cite='a&amp;b'>A</DEL>",
    '<del datetime="2026-01-02" cite="a&amp;b">A</del>'
  ]
]);
trees("tables", [
  [
    "the-tbody-element tables",
    "<table><tbody><tr><td>A<tbody><tr><td>B",
    "<table><tbody><tr><td>A</td></tr></tbody><tbody><tr><td>B</td></tr></tbody></table>"
  ],
  [
    "table-descriptions-techniques table-examples",
    "<table><caption>T<col><tr><th>N<th>V<tr><td>A<td>1",
    "<table><caption>T</caption><colgroup><col></colgroup><tbody><tr><th>N</th><th>V</th></tr><tr><td>A</td><td>1</td></tr></tbody></table>"
  ],
  [
    "header-and-data-cell-semantics",
    "<tr><th scope=row>A<td headers=h>B",
    '<tbody><tr><th scope="row">A</th><td headers="h">B</td></tr></tbody>',
    "table"
  ]
]);
trees("form-elements", [
  [
    "the-textarea-element",
    "<textarea>\r\n&amp;<b>x</textarea>",
    "<textarea>&amp;&lt;b&gt;x</textarea>"
  ],
  ["the-button-element", "<button>A<button>B", "<button>A</button><button>B</button>"]
]);
trees("embedded-content", [
  [
    "the-img-element embedded-content",
    "<picture><source srcset=x><IMAGE alt='A&amp;B'></picture>",
    '<picture><source srcset="x"><img alt="A&amp;B"></picture>'
  ]
]);
trees("embedded-content-other", [
  [
    "svg-0",
    "<svg viewbox='0 0 2 2'><lineargradient/></svg>",
    '<svg viewBox="0 0 2 2"><linearGradient></linearGradient></svg>'
  ],
  ["mathml", "<math><mi/><mo>+</mo></math>", "<math><mi></mi><mo>+</mo></math>"]
]);
trees("syntax", [
  ["cdata-sections", "<svg><![CDATA[a<b]]></svg>", "<svg>a&lt;b</svg>"],
  [
    "writing",
    "<!doctype html><title>Doc</title><p>Hello &copy;",
    "<!DOCTYPE html><html><head><title>Doc</title></head><body><p>Hello ©</p></body></html>",
    ""
  ]
]);
trees("parsing", [
  [
    "cdata-section-state",
    "<math><![CDATA[<i>&amp;]]></math>",
    "<math>&lt;i&gt;&amp;amp;</math>"
  ],
  ["cdata-section-bracket-state", "<svg><![CDATA[A]B]]></svg>", "<svg>A]B</svg>"],
  ["cdata-section-end-state", "<svg><![CDATA[A]]]><g/></svg>", "<svg>A]<g></g></svg>"],
  [
    "parsing-main-inforeign",
    "<svg><foreignobject><p>A</foreignobject></svg>",
    "<svg><foreignObject><p>A</p></foreignObject></svg>"
  ],
  [
    "parsing-main-inframeset other-parsing-state-flags",
    "<frameset><frame><div>x</div></frameset>",
    "<html><head></head><frameset><frame></frameset></html>",
    ""
  ],
  [
    "parsing-main-afterframeset",
    "<frameset></frameset><!--ok-->x",
    "<html><head></head><frameset></frameset><!--ok--></html>",
    ""
  ],
  [
    "the-after-after-frameset-insertion-mode",
    "<frameset></frameset></html><!--ok-->",
    "<html><head></head><frameset></frameset></html><!--ok-->",
    ""
  ],
  [
    "parsing overview-of-the-parsing-model tree-construction",
    "<TITLE>x&amp;y</title><table><td>1",
    "<html><head><title>x&amp;y</title></head><body><table><tbody><tr><td>1</td></tr></tbody></table></body></html>",
    ""
  ],
  [
    "tokenization parse-state",
    "<p NAME=one name=two>&amp;&#x41;",
    '<p name="one">&amp;A</p>'
  ],
  [
    "an-introduction-to-error-handling-and-strange-cases-in-the-parser",
    "<b><i>A</b>B</i>",
    "<b><i>A</i></b><i>B</i>"
  ],
  [
    "character-encodings parsing-with-a-known-character-encoding",
    "\ufeff<meta charset=windows-1252>é",
    '<html><head><meta charset="windows-1252"></head><body>é</body></html>',
    ""
  ]
]);

trees("dom", [
  [
    "dom documents the-document-object",
    "<!DOCTYPE html><title>Doc</title>Body",
    "<!DOCTYPE html><html><head><title>Doc</title></head><body>Body</body></html>",
    ""
  ],
  [
    "kinds-of-content metadata-content",
    "<title>Header</title><p>Body",
    "<html><head><title>Header</title></head><body><p>Body</p></body></html>",
    ""
  ],
  [
    "sectioning-content heading-content flow-content",
    "<article><h1>News</h1><section><h2>Local</h2><p>Item",
    "<article><h1>News</h1><section><h2>Local</h2><p>Item</p></section></article>"
  ],
  [
    "paragraphs content-models phrasing-content",
    "<p><em>One</em><div>Two</div>",
    "<p><em>One</em></p><div>Two</div>"
  ],
  [
    "transparent-content-models interactive-content",
    "<a><section><a>Two</a></section>",
    "<a></a><section><a></a><a>Two</a></section>"
  ],
  [
    "the-nothing-content-model embedded-content-2",
    "<img alt=x>after</img>tail",
    '<img alt="x">aftertail'
  ],
  [
    "element-definitions elements palpable-content semantics-2",
    "<p><strong>A&amp;B</strong><p>C",
    "<p><strong>A&amp;B</strong></p><p>C</p>"
  ],
  [
    "script-supporting-elements",
    "<table><template><tr><td>A</template><tr><td>B",
    "<table><template><tr><td>A</td></tr></template><tbody><tr><td>B</td></tr></tbody></table>"
  ],
  [
    "authoring-conformance-criteria-for-bidirectional-algorithm-formatting-characters",
    "<bdi>&#x2067;אב&#x2069;</bdi>",
    "<bdi>\u2067אב\u2069</bdi>"
  ]
]);
trees("introduction", [
  [
    "introduction a-quick-introduction-to-html is-this-html5?",
    "<!doctype html><title>T&amp;C</title><p>Hi!",
    "<!DOCTYPE html><html><head><title>T&amp;C</title></head><body><p>Hi!</p></body></html>",
    ""
  ],
  [
    "background",
    "<p>H<sub>2</sub>O &ne; O<sub>2</sub>",
    "<p>H<sub>2</sub>O ≠ O<sub>2</sub></p>"
  ],
  ["html-vs-xhtml", "<DIV/><p>x", "<div><p>x</p></div>"],
  [
    "syntax-errors how-to-catch-mistakes-when-writing-html:-validators-and-conformance-checkers",
    "<p id=A ID=B>A</br>",
    '<p id="A">A<br></p>'
  ],
  [
    "extensibility design-notes",
    "<x-chart DATA-y=3><p>Fallback</x-chart>",
    '<x-chart data-y="3"><p>Fallback</p></x-chart>'
  ],
  [
    "conformance-requirements-for-authors restrictions-on-content-models-and-on-attribute-values",
    "<p>One<section>Two</section></p>",
    "<p>One</p><section>Two</section><p></p>"
  ],
  [
    "presentational-markup history-2",
    "<p><font color=red>A<p>B",
    '<p><font color="red">A</font></p><p><font color="red">B</font></p>'
  ],
  [
    "writing-secure-applications-with-html",
    "<p>&lt;strong&gt;X&lt;/strong&gt; &amp; Y",
    "<p>&lt;strong&gt;X&lt;/strong&gt; &amp; Y</p>"
  ],
  [
    "typographic-conventions",
    "<pre><code>&lt;em&gt; &amp; &lt;var&gt;</code>",
    "<pre><code>&lt;em&gt; &amp; &lt;var&gt;</code></pre>"
  ]
]);
trees("semantics", [
  [
    "the-root-element semantics document-metadata",
    "<html lang=es><title>A&amp;B</title><p>C",
    '<html lang="es"><head><title>A&amp;B</title></head><body><p>C</p></body></html>',
    ""
  ],
  [
    "standard-metadata-names",
    "<META name=description content='A &amp; B'>x",
    '<html><head><meta name="description" content="A &amp; B"></head><body>x</body></html>',
    ""
  ],
  [
    "other-metadata-names",
    "<meta name=theme-color content='#fff'><body>x",
    '<html><head><meta name="theme-color" content="#fff"></head><body>x</body></html>',
    ""
  ]
]);
trees("semantics-other", [
  [
    "common-idioms conversations",
    "<p><b>A:</b> Hello<p><b>B:</b> Hi",
    "<p><b>A:</b> Hello</p><p><b>B:</b> Hi</p>"
  ],
  [
    "footnotes",
    "<p>A<sup><a href=#n>1</a></sup><aside id=n>Note",
    '<p>A<sup><a href="#n">1</a></sup></p><aside id="n">Note</aside>'
  ],
  [
    "tag-clouds",
    "<ul><li><a rel=tag>A<li><a rel=tag>B",
    '<ul><li><a rel="tag">A</a></li><li><a rel="tag">B</a></li></ul>'
  ]
]);
trees("scripting", [
  [
    "restrictions-for-contents-of-script-elements",
    "<script><!--<script></script>--></script><p>x",
    "<script><!--<script></script>--></script><p>x</p>"
  ],
  [
    "inline-documentation-for-external-scripts",
    "<script src=x>/* <b>&amp; */</script>End",
    '<script src="x">/* <b>&amp; */</script>End'
  ]
]);
trees("infrastructure", [
  [
    "infrastructure dom-trees terminology",
    "<template><b>text</template>outside",
    "<template><b>text</b></template>outside"
  ],
  [
    "encoding-terminology",
    "\ufeff<p>π&#960;",
    "<html><head></head><body><p>ππ</p></body></html>",
    ""
  ],
  [
    "extensibility-2",
    "<x-date data-day=5/>note",
    '<x-date data-day="5/">note</x-date>'
  ],
  [
    "plugins",
    "<object><p>Fallback</object>after",
    "<object><p>Fallback</p></object>after"
  ]
]);

// The microdata chapter specifies attribute syntax and vocabulary examples.
// Keep tree examples separate from semantic extraction and format conversion.
trees("microdata", [
  [
    "microdata overview introduction-7 the-basic-syntax items",
    "<section itemscope><p itemprop=name>A &amp; B</section>",
    '<section itemscope=""><p itemprop="name">A &amp; B</p></section>'
  ],
  [
    "typed-items mdvocabs",
    "<div itemscope itemtype='https://schema.org/Person'><p itemprop=name>Eva",
    '<div itemscope="" itemtype="https://schema.org/Person"><p itemprop="name">Eva</p></div>'
  ],
  [
    "associating-names-with-items names:-the-itemprop-attribute",
    "<p itemscope><data itemprop='a b' value=4>four",
    '<p itemscope=""><data itemprop="a b" value="4">four</data></p>'
  ],
  [
    "global-identifiers-for-items",
    "<span itemscope itemtype='https://schema.org/Book' itemid='urn:isbn:9780140328721'>Book",
    '<span itemscope="" itemtype="https://schema.org/Book" itemid="urn:isbn:9780140328721">Book</span>'
  ],
  [
    "licensing-works",
    "<figure itemscope><a itemprop=license href='/rights?a&amp;b'>Terms</figure>",
    '<figure itemscope=""><a itemprop="license" href="/rights?a&amp;b">Terms</a></figure>'
  ],
  [
    "vcard examples-2",
    "<section itemscope itemtype='http://microformats.org/profile/hcard'><p itemprop=fn>José",
    '<section itemscope="" itemtype="http://microformats.org/profile/hcard"><p itemprop="fn">José</p></section>'
  ],
  [
    "vevent examples-3",
    "<article itemscope><time itemprop=dtstart datetime=2026-01-01>January</article>",
    '<article itemscope=""><time itemprop="dtstart" datetime="2026-01-01">January</time></article>'
  ]
]);

// Legacy tree construction, distinct from authoring conformance diagnostics.
// Compare the recovered DOM to independent HTML document and fragment parsing.
trees("obsolete", [
  [
    "frames",
    "<frameset cols='50%,*'><frame name=left><frameset rows='*'><frame name=right></frameset></frameset>",
    '<html><head></head><frameset cols="50%,*"><frame name="left"><frameset rows="*"><frame name="right"></frameset></frameset></html>',
    ""
  ],
  [
    "non-conforming-features",
    "<p>A<center><font color=red>B</font></center><p>C<dir><li>D</dir>",
    '<p>A</p><center><font color="red">B</font></center><p>C</p><dir><li>D</li></dir>'
  ],
  [
    "obsolete",
    "<listing>\nA &amp; B</listing><xmp><b>raw</b></xmp>",
    "<listing>A &amp; B</listing><xmp><b>raw</b></xmp>"
  ],
  [
    "requirements-for-implementations",
    "<p><b>one<marquee><i>two</marquee>three",
    "<p><b>one<marquee><i>two</i></marquee>three</b></p>"
  ]
]);

// WHATWG §16.1.1 lists eight warnings. Invalid legacy attribute values and
// attributes in other namespaces must not be misclassified as these warnings.
for (const [id, input, expected] of [
  [
    "discouraged",
    `<img border=0><script src='a.js' charset=UTF-8 language=Javascript type=TEXT/JAVASCRIPT></script><script language=javascript></script><script type=application/x-javascript></script><style type=TEXT/CSS></style><a id=link name=link></a><input type=NUMBER maxlength=4 size=3>`,
    "img border\nscript charset\nscript language\nscript type\nscript language\nscript type\nstyle type\na name\ninput maxlength\ninput size\n"
  ],
  [
    "clean",
    `<img alt=a><script src='a.js'></script><style></style><a id=link></a><input type=text maxlength=4 size=3>`,
    ""
  ],
  [
    "excluded",
    `<img border=00><script charset=latin1 language=javascript type=module></script><script type='text/javascript; charset=utf-8'></script><style type=text/plain></style><a name=''></a><svg><a name=x></a><style type=text/css></style></svg>`,
    ""
  ]
]) {
  sections.push({
    id: `obsolete-warning-${id}`,
    feature: "sections/obsolete.html#warnings-for-obsolete-but-conforming-features",
    context: "div",
    input,
    expected,
    warnings: true
  });
}
