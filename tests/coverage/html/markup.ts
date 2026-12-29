// Extracts from the pinned WHATWG snapshot (CC BY 4.0), independently
// parsed and serialized by html5lib. These sections are explanatory prose.
import prose from "./prose.json" with { type: "json" };
import { sections } from "./sections.ts";
import { attributes } from "./attributes.ts";
import { elements } from "./elements.ts";
import { templates } from "./templates.ts";
import { scripts } from "./scripts.ts";
import { syntax } from "./syntax.ts";

export type MarkupCase = {
  id: string;
  feature: string;
  context: string;
  input: string;
  expected: string;
  formAncestor?: boolean;
  document?: boolean;
  warnings?: boolean;
  property?: string;
};

const parsing = "sections/parsing.html#parsing-html-fragments";
const serialization = "sections/parsing.html#serialising-html-fragments";
const activeFormatting = "sections/parsing.html#the-list-of-active-formatting-elements";
const unclosedFormatting = "sections/parsing.html#unclosed-formatting-elements";

function formatting(
  id: string,
  input: string,
  expected: string,
  feature = activeFormatting,
  context = "div"
): MarkupCase {
  return { id, feature, context, input, expected };
}

function fragment(
  id: string,
  context: string,
  input: string,
  expected: string,
  formAncestor = false
): MarkupCase {
  return { id, feature: parsing, context, input, expected, formAncestor };
}

export const markup: MarkupCase[] = [
  ...prose,
  ...sections,
  ...scripts,
  ...syntax,
  ...elements,
  ...attributes,
  fragment(
    "fragment-form-block-end",
    "div",
    "<form><div></form>x",
    "<form><div>x</div></form>"
  ),
  fragment(
    "fragment-form-implied-paragraph-end",
    "div",
    "<form><p></form>x",
    "<form><p></p></form>x"
  ),
  fragment(
    "fragment-form-inline-end",
    "div",
    "<form><span></form>x",
    "<form><span>x</span></form>"
  ),
  fragment(
    "fragment-form-scope-barrier",
    "div",
    "<form><object></form>x</object>y<form>z",
    "<form><object>x</object>y<form>z</form></form>"
  ),
  ...templates,
  formatting(
    "misnested-inline",
    "<p>1<b>2<i>3</b>4</i>5",
    "<p>1<b>2<i>3</i></b><i>4</i>5</p>",
    "sections/parsing.html#misnested-tags:-b-i-/b-/i"
  ),
  formatting(
    "misnested-block",
    "<b>1<p>2</b>3</p>",
    "<b>1</b><p><b>2</b>3</p>",
    "sections/parsing.html#misnested-tags:-b-p-/b-/p"
  ),
  formatting(
    "reconstruct-attributes",
    "<p><b class=x>1<p>2",
    '<p><b class="x">1</b></p><p><b class="x">2</b></p>'
  ),
  formatting(
    "reconstruct-chain",
    "<p><b><i><u>1<p>2",
    "<p><b><i><u>1</u></i></b></p><p><b><i><u>2</u></i></b></p>"
  ),
  formatting(
    "reconstruct-before-inline",
    "<p><b>1<p><span>2</span>3",
    "<p><b>1</b></p><p><b><span>2</span>3</b></p>"
  ),
  formatting(
    "reconstruct-before-void",
    "<p><b>1<p><br>2",
    "<p><b>1</b></p><p><b><br>2</b></p>"
  ),
  formatting(
    "reconstruct-end-br",
    "<p><b>1<p></br>2",
    "<p><b>1</b></p><p><b><br>2</b></p>"
  ),
  formatting(
    "reconstruct-before-button",
    "<p><b>1<p><button>2</button>3",
    "<p><b>1</b></p><p><b><button>2</button>3</b></p>"
  ),
  formatting(
    "reconstruct-unclosed-block",
    "<div><b>1</div>2",
    "<div><b>1</b></div><b>2</b>",
    unclosedFormatting
  ),
  formatting(
    "reconstruct-unclosed-list",
    "<ul><li><b>1<li>2</ul>3",
    "<ul><li><b>1</b></li><li><b>2</b></li></ul><b>3</b>",
    unclosedFormatting
  ),
  formatting(
    "reconstruct-table",
    "<p><b>1<table><tr><td>2</table>3",
    "<p><b>1</b></p><table><tbody><tr><td>2</td></tr></tbody></table><b>3</b>"
  ),
  formatting(
    "reconstruct-whitespace",
    "<p><b>1<p> \n2",
    "<p><b>1</b></p><p><b> \n2</b></p>"
  ),
  formatting(
    "adoption-ordinary-node",
    "<b><span><p>1</b>2",
    "<b><span></span></b><p><b>1</b>2</p>"
  ),
  formatting(
    "adoption-clone-attributes",
    "<b class=b><i class=i><p>1</b>2</i>3",
    '<b class="b"><i class="i"></i></b><i class="i"></i><p><i class="i"><b class="b">1</b>2</i>3</p>'
  ),
  formatting(
    "adoption-inner-limit",
    "<b><i><u><s><em><p>1</b>2",
    "<b><i><u><s><em></em></s></u></i></b><u><s><em><p><b>1</b>2</p></em></s></u>"
  ),
  formatting(
    "adoption-multiple-blocks",
    "<b><div>1<p>2</b>3</p>4</div>5",
    "<b></b><div><b>1</b><p><b>2</b>3</p>4</div>5"
  ),
  formatting(
    "adoption-repeated-end",
    "<b><i>1</b>2</b>3</i>4",
    "<b><i>1</i></b><i>23</i>4"
  ),
  formatting("adoption-absent-formatting", "<p><b>1</p></b>2", "<p><b>1</b></p>2"),
  formatting(
    "adoption-fallback-end",
    "<div><span>1</b>2</span>3",
    "<div><span>12</span>3</div>"
  ),
  formatting(
    "adoption-special-barrier",
    "<span><div>1</span>2</div>3",
    "<span><div>12</div>3</span>"
  ),
  formatting(
    "nested-anchor",
    "<a href=a>1<a href=b>2</a>3</a>",
    '<a href="a">1</a><a href="b">2</a>3'
  ),
  formatting(
    "nested-anchor-block",
    "<a href=a><div>1<a href=b>2</a>3</div>4",
    '<a href="a"></a><div><a href="a">1</a><a href="b">2</a>3</div>4'
  ),
  formatting(
    "nested-nobr",
    "<nobr>1<nobr>2</nobr>3</nobr>",
    "<nobr>1</nobr><nobr>2</nobr>3"
  ),
  formatting(
    "formatting-object-marker",
    "<b>1<object><i>2</object>3",
    "<b>1<object><i>2</i></object>3</b>"
  ),
  formatting(
    "formatting-object-scope",
    "<b>1<object>2</b>3</object>4",
    "<b>1<object>23</object>4</b>"
  ),
  formatting(
    "formatting-applet-marker",
    "<b>1<applet><i>2</applet>3",
    "<b>1<applet><i>2</i></applet>3</b>"
  ),
  formatting(
    "formatting-marquee-marker",
    "<b>1<marquee><i>2</marquee>3",
    "<b>1<marquee><i>2</i></marquee>3</b>"
  ),
  formatting(
    "formatting-cell-marker",
    "<table><tr><td><b>1<td>2</table>3",
    "<table><tbody><tr><td><b>1</b></td><td>2</td></tr></tbody></table>3"
  ),
  formatting(
    "formatting-cell-end-marker",
    "<table><tr><td><b>1</td><td>2</td></tr></table>3",
    "<table><tbody><tr><td><b>1</b></td><td>2</td></tr></tbody></table>3"
  ),
  formatting(
    "formatting-cell-table-end",
    "<table><tr><td><b>1</table>2",
    "<table><tbody><tr><td><b>1</b></td></tr></tbody></table>2"
  ),
  formatting(
    "formatting-caption-marker",
    "<table><caption><b>1</caption><tr><td>2</table>3",
    "<table><caption><b>1</b></caption><tbody><tr><td>2</td></tr></tbody></table>3"
  ),
  formatting(
    "formatting-caption-implied-end",
    "<table><caption><b>1<tr><td>2</table>3",
    "<table><caption><b>1</b></caption><tbody><tr><td>2</td></tr></tbody></table>3"
  ),
  formatting(
    "formatting-caption-table-end",
    "<table><caption><b>1</table>2",
    "<table><caption><b>1</b></caption></table>2"
  ),
  formatting(
    "formatting-foster",
    "<table><b><i>1</b>2</i><tr><td>3</table>4",
    "<b><i>1</i></b><i>2</i><table><tbody><tr><td>3</td></tr></tbody></table>4"
  ),
  formatting(
    "formatting-foster-adoption",
    "<table><b><p>1</b>2<tr><td>3</table>4",
    "<b></b><p><b>1</b>2</p><table><tbody><tr><td>3</td></tr></tbody></table>4"
  ),
  formatting(
    "formatting-noah-ark",
    "<p><b><b><b><b>1<p>2",
    "<p><b><b><b><b>1</b></b></b></b></p><p><b><b><b>2</b></b></b></p>"
  ),
  formatting(
    "formatting-noah-ark-attributes",
    "<p><b x=1 y=2><b y=2 x=1><b x=1 y=2><b y=2 x=1>1<p>2",
    '<p><b x="1" y="2"><b y="2" x="1"><b x="1" y="2"><b y="2" x="1">1</b></b></b></b></p><p><b y="2" x="1"><b x="1" y="2"><b y="2" x="1">2</b></b></b></p>'
  ),
  formatting(
    "formatting-distinct-attributes",
    "<p><b x=1><b x=2><b x=3><b x=4>1<p>2",
    '<p><b x="1"><b x="2"><b x="3"><b x="4">1</b></b></b></b></p><p><b x="1"><b x="2"><b x="3"><b x="4">2</b></b></b></b></p>'
  ),
  formatting(
    "formatting-markers-reset-limit",
    "<p><b><b><b><b>1<object><b><b><b><b>2<p>3</object>4<p>5",
    "<p><b><b><b><b>1<object><b><b><b><b>2<p>3</p></b></b></b></b></object>4</b></b></b></b></p><p><b><b><b>5</b></b></b></p>"
  ),
  formatting(
    "formatting-cell-reconstruction",
    "<table><tr><td><p><b>1<p>2<td>3</table>4",
    "<table><tbody><tr><td><p><b>1</b></p><p><b>2</b></p></td><td>3</td></tr></tbody></table>4"
  ),
  formatting(
    "formatting-fragment-row",
    "<td><b>1<tr><td>2</td>x",
    "<td><b>1</b></td><td>2</td>x",
    activeFormatting,
    "tr"
  ),
  formatting(
    "formatting-fragment-section",
    "<tr><td><b>1<tbody><tr><td>2</td>x",
    "<tr><td><b>1</b></td></tr><tr><td>2</td></tr>x",
    activeFormatting,
    "tbody"
  ),
  ...[
    "a",
    "b",
    "big",
    "code",
    "em",
    "font",
    "i",
    "nobr",
    "s",
    "small",
    "strike",
    "strong",
    "tt",
    "u"
  ].map((tag) =>
    formatting(
      `unclosed-formatting-${tag}`,
      `<p><${tag} class=x>1<p>2`,
      `<p><${tag} class="x">1</${tag}></p><p><${tag} class="x">2</${tag}></p>`,
      unclosedFormatting
    )
  ),
  fragment("fragment-paragraphs", "div", "<p>a<p>b", "<p>a</p><p>b</p>"),
  fragment(
    "fragment-table",
    "table",
    "x<tr><td>A<td>B</tr>y",
    "x<tbody><tr><td>A</td><td>B</td></tr></tbody>y"
  ),
  fragment(
    "fragment-table-section",
    "tbody",
    "x<td>A<tr><td>B<tbody><tr><td>C",
    "x<tr><td>A</td></tr><tr><td>B</td></tr><tr><td>C</td></tr>"
  ),
  fragment(
    "fragment-table-row",
    "tr",
    "x<td>A<td>B<tr><td>C",
    "x<td>A</td><td>B</td><td>C</td>"
  ),
  fragment(
    "fragment-table-columns",
    "colgroup",
    "x<col><colgroup><col>y<span>z",
    "<col><col>"
  ),
  fragment("fragment-table-cell", "td", "<p>a</td><td>b<p>c", "<p>ab</p><p>c</p>"),
  fragment(
    "fragment-rcdata",
    "textarea",
    "\n&amp;<b>x</textarea><p>y",
    "\n&amp;&lt;b&gt;x&lt;/textarea&gt;&lt;p&gt;y"
  ),
  fragment(
    "fragment-title",
    "title",
    "&lt;</title><b>y",
    "&lt;&lt;/title&gt;&lt;b&gt;y"
  ),
  ...["style", "script", "xmp", "iframe", "noembed", "noframes", "plaintext"].map(
    (context) =>
      fragment(
        `fragment-rawtext-${context}`,
        context,
        `a</${context}><b>&amp;`,
        `a&lt;/${context}&gt;&lt;b&gt;&amp;amp;`
      )
  ),
  fragment(
    "fragment-scripting-disabled-noscript",
    "noscript",
    "<p>&amp;</p>",
    "<p>&amp;</p>"
  ),
  fragment(
    "fragment-head",
    "head",
    "<title>T</title><p>X<meta name=x>",
    '<title>T</title><p>X<meta name="x"></p>'
  ),
  fragment(
    "fragment-html",
    "html",
    "<title>T</title><p>X",
    "<head><title>T</title></head><body><p>X</p></body>"
  ),
  fragment(
    "fragment-form-context",
    "form",
    "<form><input></form><input>",
    "<input><input>"
  ),
  fragment(
    "fragment-form-ancestor",
    "div",
    '<form id="ignored"><input></form><form id="allowed"><input>',
    '<input><form id="allowed"><input></form>',
    true
  ),
  fragment(
    "fragment-body-tokens",
    "div",
    "<!doctype html><html id=x><head><body id=y><p>z</body></html>tail",
    "<p>ztail</p>"
  ),
  fragment("fragment-preserves-bom", "div", "\ufeff<p>x", "\ufeff<p>x</p>"),
  fragment("fragment-empty", "div", "", ""),
  {
    id: "serialize-document",
    feature: serialization,
    context: "html",
    document: true,
    input:
      "<!doctype html><title>T</title><p a='\"&amp;<>&nbsp;'>\"&amp;<br>&nbsp;</p><!--a-->",
    expected:
      '<!DOCTYPE html><html><head><title>T</title></head><body><p a="&quot;&amp;&lt;&gt;&nbsp;">"&amp;<br>&nbsp;</p><!--a--></body></html>'
  },
  {
    id: "serialize-rawtext",
    feature: serialization,
    context: "html",
    document: true,
    input:
      '<style>a<b>&amp;</style><script>"<&amp;"</script><textarea>&lt;&amp;</textarea>',
    expected:
      '<html><head><style>a<b>&amp;</style><script>"<&amp;"</script></head><body><textarea>&lt;&amp;</textarea></body></html>'
  },
  {
    id: "serialize-processing-instruction",
    feature: serialization,
    context: "html",
    document: true,
    input: "<?example a?b?><p>ok",
    expected: "<?example a?b?><html><head></head><body><p>ok</p></body></html>"
  }
];
