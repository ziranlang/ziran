// The attributes, texts and comments of a page's nodes. Each line is one expression with
// its value.
import { print } from "ziran";

const TESTS = [
  "[b.getAttribute('ID'), b.getAttribute('no'), b.hasAttribute('Class'), b.hasAttributes(), b.getAttributeNames().join()].join('|')",
  "(b.setAttribute('FOO', 5), b.getAttribute('foo') + b.outerHTML.slice(0, 50))",
  "b.setAttribute('a b', 1)",
  "b.setAttribute('', 1)",
  "b.setAttribute('x')",
  "b.getAttribute()",
  'b.setAttribute("q\'", 1)',
  "(b.setAttribute('n', null), b.getAttribute('n'))",
  "[b.toggleAttribute('t'), b.hasAttribute('t'), b.toggleAttribute('t'), b.hasAttribute('t'), b.toggleAttribute('t', true), b.toggleAttribute('t', true), b.toggleAttribute('t', false), b.toggleAttribute('t', undefined), b.removeAttribute('t'), b.toggleAttribute('t', 0)].join()",
  "b.toggleAttribute(' ')",
  "b.toggleAttribute()",
  "(b.removeAttribute('foo'), b.removeAttribute('nothing'), b.removeAttribute(\"q'\"), b.removeAttribute('n'), b.getAttributeNames().join())",
  "b.attributes.length",
  "b.attributes[0].name + '=' + b.attributes[0].value",
  "b.attributes.item(1).name",
  "b.attributes.item(9)",
  "b.attributes[9]",
  "b.attributes.id.value",
  "b.attributes.nothing",
  "b.attributes.getNamedItem('CLASS').value",
  "b.attributes.getNamedItem('x')",
  "b.attributes === b.attributes",
  "b.attributes[0] === b.attributes.id && b.getAttributeNode('id') === b.attributes[0]",
  "Object.keys(b.attributes).join()",
  "Object.getOwnPropertyNames(b.attributes).join()",
  "[...b.attributes].map((a) => a.name + '=' + a.value).join()",
  "Array.from(b.attributes, (a) => a.name).join()",
  "'id' in b.attributes",
  "'no' in b.attributes",
  "0 in b.attributes",
  "b.attributes instanceof NamedNodeMap",
  "Object.prototype.toString.call(b.attributes) + b.attributes[0]",
  "b.attributes.hasOwnProperty('id')",
  "b.attributes.constructor.name",
  "(() => { const a = b.getAttributeNode('id'); return [a.nodeType, a.nodeName, a.localName, a.prefix, a.namespaceURI, a.specified, a.ownerElement === b, a.nodeValue, a.textContent, a.parentNode, a.firstChild, a.ownerDocument === document, a.isConnected, a.childNodes.length].join('|'); })()",
  "b.getAttributeNode('id') instanceof Attr && b.getAttributeNode('id') instanceof Node",
  "(() => { const a = b.getAttributeNode('data-x'); a.value = 'new'; const one = b.dataset.x; b.dataset.x = 'other'; const two = a.value; b.removeAttribute('data-x'); return [one, two, a.value, a.ownerElement, b.getAttributeNode('data-x')].join('|'); })()",
  "(() => { const a = document.createAttribute('Data-Y'); a.value = 'w'; const old = b.setAttributeNode(a); return [a.name, old, b.dataset.y, a.ownerElement === b, b.attributes['data-y'] === a, b.setAttributeNode(a) === a].join('|'); })()",
  "(() => { const a = document.createAttribute('data-y'); a.value = 'z'; const was = b.getAttributeNode('data-y'); const old = b.setAttributeNode(a); return [old === was, old.value, old.ownerElement, b.dataset.y].join('|'); })()",
  "p.setAttributeNode(b.getAttributeNode('id'))",
  "b.setAttributeNode('x')",
  "b.removeAttributeNode(document.createAttribute('id'))",
  "(() => { const a = b.getAttributeNode('data-y'); const r = b.removeAttributeNode(a); return [r === a, a.value, b.hasAttribute('data-y')].join(); })()",
  "b.removeAttributeNode()",
  "b.attributes.removeNamedItem('zz')",
  "(() => { b.title = 't'; const a = b.attributes.removeNamedItem('title'); return a.value + b.hasAttribute('title') + '[' + b.title + ']'; })()",
  "(() => { const a = document.createAttribute('lang'); a.value = 'de'; b.attributes.setNamedItem(a); return b.lang; })()",
  "document.createAttribute('')",
  "document.createAttribute()",
  "document.createAttribute('a b')",
  "(() => { const a = b.getAttributeNode('id').cloneNode(); return [a.value, a.ownerElement, a.isEqualNode(b.getAttributeNode('id')), a === b.getAttributeNode('id')].join(); })()",
  "(b.setAttributeNS(null, 'Mixed', 1), b.getAttributeNS(null, 'Mixed') + b.getAttributeNS('', 'Mixed') + b.hasAttributeNS(null, 'mixed') + b.getAttributeNS('x', 'Mixed'))",
  "b.setAttributeNS(null, 'a:b', 1)",
  "(() => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'use'); s.setAttributeNS('http://www.w3.org/1999/xlink', 'xlink:href', '#a'); const a = s.attributes[0]; return [s.getAttribute('xlink:href'), s.getAttributeNS('http://www.w3.org/1999/xlink', 'href'), a.name, a.localName, a.prefix, a.namespaceURI, s.hasAttributeNS(null, 'xlink:href')].join('|'); })()",
  "(() => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'use'); s.setAttribute('viewBox', 1); s.removeAttributeNS(null, 'viewBox'); return s.attributes.length; })()",
  "b.getAttributeNS(null)",
  "[b.ariaLabel, b.role, b.ariaHidden].join('|')",
  "(b.ariaHidden = 'true', b.role = 'button', b.ariaValueNow = 5, b.getAttribute('aria-hidden') + b.getAttribute('role') + b.getAttribute('aria-valuenow') + b.ariaValueNow)",
  "(b.role = null, b.ariaHidden = null, b.hasAttribute('role') + '' + b.hasAttribute('aria-hidden') + b.role)",
  "(() => { const t = document.createTextNode('hello world'); t.appendData('!'); const a = t.data; t.insertData(5, ','); const c = t.data; t.deleteData(0, 7); const d = t.data; t.replaceData(0, 5, 'moon'); return [a, c, d, t.data, t.substringData(1, 2), t.substringData(2, 99), t.length].join('|'); })()",
  "document.createTextNode('ab').substringData(3, 1)",
  "document.createTextNode('ab').insertData(-1, 'x')",
  "document.createTextNode('ab').deleteData(1)",
  "document.createTextNode('ab').appendData()",
  "(() => { const c = document.createComment('abc'); c.replaceData(1, 1, 'XY'); return c.data + c.nodeValue + c.length; })()",
  "(() => { const t = document.createTextNode('ä€😀z'); return [t.length, t.substringData(1, 1), t.substringData(4, 1)].join(); })()",
  "(() => { const m = document.createElement('p'); m.append('hello world'); const t = m.firstChild, u = t.splitText(5); return [t.data, u.data, m.childNodes.length, u.previousSibling === t, t.wholeText, u.wholeText].join('|'); })()",
  "document.createTextNode('ab').splitText(3)",
  "document.createTextNode('ab').splitText()",
  "document.createTextNode('ab').splitText(1).data",
  "(() => { const t = document.createTextNode('ab'); t.data = null; const a = t.data; t.nodeValue = 'c'; const b = t.textContent; t.textContent = 7; return [a, b, t.data].join('|'); })()",
  "(() => { b.nodeValue = 'x'; document.textContent = 'y'; return b.nodeValue + '' + document.textContent + document.body.contains(b); })()",
  "Object.getPrototypeOf(document.createTextNode('')).constructor.name + document.createTextNode('').splitText.name"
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
