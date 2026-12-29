import type { browserProbes } from "./browser.ts";

const setup = `const p=new window.XSLTProcessor();const parser=new window.DOMParser();const xml=parser.parseFromString('<items><item>a</item><item>b</item></items>','application/xml');const sheet=parser.parseFromString('<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"><xsl:param name="prefix">value</xsl:param><xsl:template match="/"><result><xsl:value-of select="$prefix"/>:<xsl:value-of select="count(items/item)"/></result></xsl:template></xsl:stylesheet>','application/xml');`;
const load = `p.importStylesheet(sheet);`;
const set = `p.setParameter(null,'prefix','rows');`;
const result = `p.transformToDocument(xml).documentElement`;

export function xmlTransforms({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "XSLTProcessor",
    setup +
      `print(p instanceof window.XSLTProcessor,Object.prototype.toString.call(p));`
  );
  group("XSLTProcessor", setup, {
    prototype: `print(Object.getPrototypeOf(p)===window.XSLTProcessor.prototype,p.constructor===window.XSLTProcessor);`,
    importStylesheet:
      load + `print(${result}.textContent,sheet.documentElement.localName);`,
    transformToDocument:
      load +
      set +
      `const r=${result};print(r.localName,r.textContent,r.ownerDocument!==xml);`,
    transformToFragment:
      load +
      set +
      `const fragment=p.transformToFragment(xml,document);print(fragment.ownerDocument===document,fragment.firstElementChild!.localName,fragment.textContent);`,
    setParameter:
      load +
      set +
      `print(${result}.textContent);p.setParameter(null,'prefix','new');print(${result}.textContent);`,
    getParameter:
      set + `print(p.getParameter(null,'prefix'),p.getParameter(null,'absent'));`,
    clearParameters:
      set +
      `p.setParameter(null,'other','two');p.clearParameters();print(p.getParameter(null,'prefix'),p.getParameter(null,'other'));`,
    removeParameter:
      load +
      set +
      `p.setParameter(null,'other','two');p.removeParameter(null,'prefix');print(${result}.textContent,p.getParameter(null,'other'));`,
    reset:
      load +
      set +
      `p.reset();print(p.getParameter(null,'prefix'));p.importStylesheet(sheet);print(${result}.textContent);`
  });
}
