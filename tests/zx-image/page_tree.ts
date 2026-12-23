// How nodes of a page go in and out of its tree, and where they are. Each line is one
// expression with its value.
import { print } from "ziran";

const TESTS = [
  "(b.append('x', document.createElement('i'), 5, null), b.innerHTML)",
  "(b.prepend('y', q), b.innerHTML)",
  "(b.replaceChildren(p, q), b.innerHTML)",
  "(b.replaceChildren(), b.innerHTML)",
  "(b.append(p, q), p.before('1', '2'), b.innerHTML)",
  "(p.after(q, '3'), b.innerHTML)",
  "(p.before(q), b.innerHTML)",
  "(q.after(q, '4'), b.innerHTML)",
  "(q.before(p, q), b.innerHTML)",
  "(q.replaceWith('5', p), b.innerHTML)",
  "(p.replaceWith(p), b.innerHTML)",
  "(p.replaceWith(), b.innerHTML)",
  "p.replaceWith('x')",
  "p.before('x')",
  "(b.replaceChildren('a'), b.firstChild.replaceWith(p, q), b.innerHTML)",
  "(b.firstChild.firstChild.after('z', 'w'), b.innerHTML)",
  "b.insertAdjacentElement('beforebegin', document.createElement('u')).localName + document.body.innerHTML.slice(0, 30)",
  "(b.previousSibling.remove(), b.insertAdjacentElement('AFTERBEGIN', q) === q) + b.innerHTML",
  "(b.insertAdjacentElement('beforeEnd', q), b.innerHTML)",
  "(p.insertAdjacentElement('afterend', document.createElement('s')), b.innerHTML)",
  "document.createElement('p').insertAdjacentElement('beforebegin', p)",
  "b.insertAdjacentElement('x', p)",
  "b.insertAdjacentElement('beforeend', 'p')",
  "b.insertAdjacentElement('beforeend')",
  "b.insertAdjacentText('beforeend', '<t>') + b.innerHTML",
  "b.insertAdjacentText('afterbegin', 5) + b.innerHTML",
  "b.insertAdjacentHTML('x', 'y')",
  "document.createElement('p').insertAdjacentHTML('afterend', 'y')",
  "b.replaceChild(document.createElement('hr'), q) === q",
  "b.innerHTML",
  "b.replaceChild(p, p) === p",
  "b.innerHTML",
  "b.replaceChild(p, q)",
  "b.replaceChild(p)",
  "b.replaceChild(p, null)",
  "b.appendChild(b)",
  "b.appendChild(document.body)",
  "b.appendChild('x')",
  "b.appendChild()",
  "b.appendChild(null)",
  "b.appendChild(document)",
  "b.insertBefore(p, q)",
  "b.insertBefore(p)",
  "b.insertBefore(q, undefined) === q",
  "b.insertBefore(p, null) === p && b.innerHTML",
  "b.removeChild(document.head)",
  "b.removeChild('x')",
  "b.firstChild.appendChild(p)",
  "document.appendChild(p)",
  "document.append('x')",
  "document.append(p)",
  "document.appendChild(document.implementation.createHTMLDocument('').doctype || p)",
  "document.createElement('p').append(document.createDocumentFragment())",
  "(() => { const f = document.createDocumentFragment(); f.append('a', p, q); b.replaceChildren(f); return f.childNodes.length + b.innerHTML; })()",
  "(() => { const f = document.createDocumentFragment(); f.append(document.createElement('i'), 'k'); b.insertBefore(f, q); return b.innerHTML; })()",
  "(() => { const f = document.createDocumentFragment(); f.append(p); return f.getElementById('p') === p && f.getElementById('z') === null; })()",
  "(() => { b.replaceChildren('a', '', 'b', q, '', 'c'); b.normalize(); return b.childNodes.length + b.innerHTML; })()",
  "(() => { q.append('m', 'n'); b.normalize(); return q.childNodes.length + q.textContent; })()",
  "b.hasChildNodes() + '' + document.createElement('p').hasChildNodes()",
  "b.getRootNode() === document",
  "p.getRootNode() === p",
  "(() => { const h = document.createElement('div'); b.append(h); const s = h.attachShadow({ mode: 'open' }); s.append(p); return (p.getRootNode() === s) + '' + (p.getRootNode({ composed: true }) === document); })()",
  "b.isSameNode(b) + '' + b.isSameNode(q) + b.isSameNode(null)",
  "b.isEqualNode(b.cloneNode(true)) + '' + b.isEqualNode(b.cloneNode()) + b.isEqualNode(null)",
  "(() => { const x = document.createElement('p'), y = document.createElement('p'); x.id = 'a'; x.title = 'b'; y.title = 'b'; const one = x.isEqualNode(y); y.id = 'a'; return one + '' + x.isEqualNode(y); })()",
  "b.contains(q) + '' + b.contains(b) + b.contains(null) + q.contains(b)",
  "b.contains()",
  "b.contains({})",
  "b.compareDocumentPosition(q) + ' ' + q.compareDocumentPosition(b) + ' ' + b.compareDocumentPosition(b)",
  "document.head.compareDocumentPosition(b) + ' ' + b.compareDocumentPosition(document.head)",
  "(b.compareDocumentPosition(document.createElement('p')) & 33)",
  "b.compareDocumentPosition(null)",
  "b.lookupNamespaceURI('') + b.lookupNamespaceURI(null) + b.lookupNamespaceURI('xml') + b.lookupNamespaceURI('q')",
  "document.lookupNamespaceURI(null)",
  "b.lookupPrefix('http://www.w3.org/1999/xhtml')",
  "b.isDefaultNamespace('http://www.w3.org/1999/xhtml') + '' + b.isDefaultNamespace('') + b.isDefaultNamespace(null)",
  "document.createDocumentFragment().lookupNamespaceURI(null)",
  "(() => { window.ran = 0; const s = document.createElement('script'); s.textContent = 'window.ran++'; const d = document.createElement('div'); d.append(s); const was = window.ran; b.append(d); const now = window.ran; b.append(d); return was + ' ' + now + ' ' + window.ran; })()",
  "(() => { window.ran = 0; b.innerHTML = '<script>window.ran++<' + '/script>'; const s = b.firstChild; document.head.append(s); const c = s.cloneNode(true); b.append(c); return window.ran; })()",
  "(() => { window.ran = ''; const f = document.createDocumentFragment(); for (const t of 'ab') { const s = document.createElement('script'); s.textContent = 'window.ran += \"' + t + '\"'; f.append(s); } b.append(f); return window.ran; })()",
  "(() => { const m = document.createElement('div'); m.innerHTML = '<p>1</p><p>2</p><p>3</p>'; for (const e of m.children) e.remove(); return m.innerHTML; })()",
  "(() => { const m = document.createElement('div'); m.innerHTML = '<p>1</p><p>2</p><p>3</p>'; for (const e of m.querySelectorAll('p')) e.remove(); return m.innerHTML; })()",
  "(() => { const m = document.createElement('select'); m.append(new Option('a'), new Option('b')); m.remove(0); return m.length + m.innerHTML; })()",
  "Node.prototype.appendChild.call(b, p) === p",
  "Element.prototype.append.call({}, p)",
  "b.append.name + b.append.length",
  "document.prepend('x')",
  "document.replaceChildren.name"
];

export function main() {
  document.body.innerHTML =
    "<div id=b class='u v u' data-x=1><p id=p>1</p>t<p id=q>2</p></div>";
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
