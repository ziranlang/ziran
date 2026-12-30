// Style sheets of XSLT. Each result is the whole text of a document or fragment.
const XSL = 'xmlns:xsl="http://www.w3.org/1999/XSL/Transform" version="1.0"';
const parse = (text) => new DOMParser().parseFromString(text, "application/xml");
const list = parse('<l a="1"><i>a&amp;é</i><i>b</i></l>');
const processor = (rules) => {
  const made = new XSLTProcessor();
  made.importStylesheet(parse(`<xsl:stylesheet ${XSL}>${rules}</xsl:stylesheet>`));
  return made;
};
const root = (body) => `<xsl:template match="/">${body}</xsl:template>`;
const show = (node) =>
  node &&
  `${node.contentType ?? "fragment"} ${(node.documentElement ?? node.firstChild)?.outerHTML ?? node.textContent}`;
for (const output of [
  "",
  '<xsl:output method="html"/>',
  '<xsl:output method="xml" encoding="ISO-8859-1"/>'
]) {
  for (const body of [
    '<b><xsl:value-of select="l/i"/></b>',
    "<html><body><p>x</p></body></html>"
  ]) {
    const made = processor(output + root(body));
    print(
      show(made.transformToDocument(list)),
      show(made.transformToFragment(list, document))
    );
  }
}
const text = processor(
  `<xsl:output method="text"/>${root('one <xsl:value-of select="l/i"/>')}`
);
print(
  text.transformToDocument(list).querySelector("pre").textContent,
  show(text.transformToFragment(list, document))
);
const named = processor(
  `<xsl:param name="p">first</xsl:param>${root('<r><xsl:value-of select="$p"/></r>')}`
);
print(show(named.transformToDocument(list)));
named.setParameter(null, "p", `it's "5"`);
print(
  show(named.transformToDocument(list)),
  named.getParameter("", "p"),
  named.getParameter(null, "q")
);
named.clearParameters();
print(show(named.transformToDocument(list)));
print(show(processor("<bad/>").transformToDocument(list)));
print(
  show(
    processor(
      root("<a><xsl:copy-of select=\"document('x.xml')\"/>x</a>")
    ).transformToDocument(list)
  )
);
named.reset();
print(named.transformToDocument(list));
try {
  named.importStylesheet(null);
} catch (error) {
  print(error.name, error.message);
}
