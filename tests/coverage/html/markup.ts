type MarkupCase = {
  id: string;
  feature: string;
  context: string;
  input: string;
  expected: string;
  formAncestor?: boolean;
  document?: boolean;
};

const parsing = "sections/parsing.html#parsing-html-fragments";
const serialization = "sections/parsing.html#serialising-html-fragments";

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
