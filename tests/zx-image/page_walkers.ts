// Tree walkers, node iterators and what a document makes. Each line is one expression
// with its value.
import { print } from "ziran";

const TESTS = [
  "(() => { const w = document.createTreeWalker(b); const out = []; while (w.nextNode()) out.push(w.currentNode.nodeName); return out.join(); })()",
  "(() => { const w = document.createTreeWalker(b, NodeFilter.SHOW_TEXT); const out = []; let n; while ((n = w.nextNode())) out.push(n.data); while ((n = w.previousNode())) out.push(n.data); return out.join(); })()",
  "(() => { const w = document.createTreeWalker(b, NodeFilter.SHOW_ELEMENT, (n) => n.id === 'q' ? NodeFilter.FILTER_REJECT : n.localName === 'p' ? NodeFilter.FILTER_SKIP : NodeFilter.FILTER_ACCEPT); const out = []; while (w.nextNode()) out.push(w.currentNode.localName); return out.join(); })()",
  "(() => { const w = document.createTreeWalker(b, 1, { acceptNode(n) { return n.localName === 'p' ? 3 : 1; } }); const f = (n) => n ? n.localName + (n.id || '') : null; return [f(w.firstChild()), f(w.nextSibling()), f(w.nextSibling()), f(w.previousSibling()), f(w.parentNode()), f(w.lastChild()), f(w.previousNode()), f(w.currentNode)].join(); })()",
  "(() => { const w = document.createTreeWalker(b); w.currentNode = q; const f = (n) => n ? n.nodeName + (n.data || '') : null; return [f(w.firstChild()), f(w.lastChild()), f(w.nextNode()), f(w.nextNode()), f(w.previousSibling()), f(w.parentNode()), f(w.parentNode()), f(w.parentNode())].join(); })()",
  "(() => { const w = document.createTreeWalker(b, 5, null); return [w.root === b, w.whatToShow, w.filter, w.currentNode === b, String(w), w instanceof TreeWalker].join(); })()",
  "document.createTreeWalker(b).whatToShow",
  "document.createTreeWalker()",
  "document.createTreeWalker('x')",
  "document.createTreeWalker(b, 1, 5)",
  "document.createTreeWalker(b, -1).whatToShow",
  "document.createTreeWalker(b, 1, {}).nextNode()",
  "document.createTreeWalker(b, 1, () => { throw new RangeError('no'); }).nextNode()",
  "(() => { const w = document.createTreeWalker(b, 1, () => { w.nextNode(); return 1; }); return w.nextNode(); })()",
  "document.createTreeWalker(b, 1, () => true).nextNode().id",
  "document.createTreeWalker(b, 1, () => 'x').nextNode()",
  "(() => { document.createTreeWalker(b).currentNode = 5; })()",
  "(() => { const i = document.createNodeIterator(b, 5); const out = []; let n; while ((n = i.nextNode())) out.push(n.nodeName); out.push(i.pointerBeforeReferenceNode); while ((n = i.previousNode())) out.push(n.nodeName); out.push(i.pointerBeforeReferenceNode, i.referenceNode === b, i.root === b, i.whatToShow, String(i), i.detach()); return out.join(); })()",
  "(() => { const m = document.createElement('div'); m.innerHTML = '<a></a><b><i></i></b><u></u>'; const i = document.createNodeIterator(m, 1); i.nextNode(); i.nextNode(); i.nextNode(); i.nextNode(); const out = [i.referenceNode.localName, i.pointerBeforeReferenceNode]; m.querySelector('b').remove(); out.push(i.referenceNode.localName, i.pointerBeforeReferenceNode, i.nextNode().localName); m.lastChild.remove(); out.push(i.referenceNode.localName, i.nextNode()); return out.join(); })()",
  "(() => { const m = document.createElement('div'); m.innerHTML = '<a></a><b><i></i></b><u></u>'; const i = document.createNodeIterator(m, 1); while (i.nextNode()); i.previousNode(); const out = [i.referenceNode.localName, i.pointerBeforeReferenceNode]; m.lastChild.remove(); out.push(i.referenceNode.localName, i.pointerBeforeReferenceNode, i.previousNode().localName); return out.join(); })()",
  "[NodeFilter.SHOW_ALL, NodeFilter.SHOW_COMMENT, NodeFilter.FILTER_SKIP, typeof NodeFilter].join()",
  "document.importNode(q).outerHTML + document.importNode(q, true).outerHTML",
  "document.importNode(document)",
  "document.adoptNode(document)",
  "document.importNode()",
  "document.importNode(5)",
  "(() => { const x = document.createElement('p'); b.append(x); return (document.adoptNode(x) === x) + '' + x.parentNode + x.ownerDocument.nodeName; })()",
  "(() => { const n = document.createProcessingInstruction('a', 'b c'); b.append(n); const out = [n.nodeType, n.nodeName, n.target, n.data, n.nodeValue, n.textContent, n.length, String(n)].join('|'); n.remove(); return out; })()",
  "document.createProcessingInstruction('1', 'b')",
  "document.createProcessingInstruction('a', '?>')",
  "document.createCDATASection('x')",
  "document.hasFocus() + '' + document.implementation.createHTMLDocument('').hasFocus()",
  "document.scrollingElement.localName",
  "[document.referrer, document.currentScript.localName, document.lastModified.length, document.prerendering, document.xmlVersion].join('|')",
  "/^\\d\\d\\/\\d\\d\\/\\d{4} \\d\\d:\\d\\d:\\d\\d$/.test(document.lastModified)",
  "(document.dir = 'rtl', document.documentElement.getAttribute('dir') + document.dir)",
  "(document.dir = '', document.bgColor = 'red', document.body.getAttribute('bgcolor') + document.bgColor + document.fgColor)",
  "(document.body.removeAttribute('bgcolor'), document.bgColor)",
  "(() => { const d = document.implementation.createDocument('http://www.w3.org/2000/svg', 'svg', null); return [d.nodeType, d.contentType, d.documentElement.nodeName, d.documentElement.namespaceURI, d.doctype, String(d), d.xmlVersion, d.childNodes.length, d.defaultView].join('|'); })()",
  "document.implementation.createDocument(null, '').childNodes.length + document.implementation.createDocument(null, null).contentType",
  "document.implementation.createDocument('')",
  "(() => { const t = document.implementation.createDocumentType('html', 'pub', 'sys'); const d = document.implementation.createDocument(null, 'a', t); return [t.name, t.publicId, t.systemId, t.nodeType, t.nodeName, d.firstChild === t, d.lastChild.nodeName, t.ownerDocument === d].join('|'); })()",
  "document.implementation.hasFeature() + '' + (document.implementation === document.implementation)",
  "document.implementation.createHTMLDocument('T').title",
  "document.doctype + '' + document.implementation.createHTMLDocument().doctype.name",
  "(() => { window.seen = []; const s = document.createElement('script'); s.id = 'in'; s.textContent = \"seen.push(document.currentScript.id); setTimeout(() => {}, 0)\"; const outer = document.currentScript; b.append(s); s.remove(); return seen.join() + (document.currentScript === outer); })()",
  "document.queryCommandSupported()",
  "[document.clear(), document.captureEvents(), document.releaseEvents()].join()",
  "[document.pointerLockElement, document.pictureInPictureElement, document.wasDiscarded, document.xmlEncoding, document.xmlStandalone, document.rootElement].join('|')"
];

export function main() {
  document.body.innerHTML =
    "<div id=b><p id=p>1</p>t<p id=q>2<i>3</i></p><!--c--></div>";
  const page: any = window;
  page.p = document.getElementById("p");
  page.q = document.getElementById("q");
  for (const text of TESTS) {
    const script = document.createElement("script");
    script.textContent =
      "{ const b = document.getElementById('b'); try { window.got = " +
      text +
      "; } catch (e) { window.got = e.name + ': ' + e.message; } }";
    page.got = "nothing";
    document.head.append(script);
    print(text.slice(0, 90) + " => " + String(page.got));
  }
}
