// The class of every node of a page, the fields that a page gives a node, and the names
// that its scripts share.
import { print } from "ziran";

const VALUES = [
  "['div', 'a', 'zork', 'section', 'x-y', 'h3', 'td', 'video'].map((t) => document.createElement(t).constructor.name)",
  "[document.body instanceof Element, document instanceof Node, document instanceof Document, document.createElement('p') instanceof HTMLDivElement]",
  "[document.createTextNode('a'), document.createComment('a'), document.createDocumentFragment(), document].map((n) => n.constructor.name)",
  "document.createElementNS('http://www.w3.org/2000/svg', 'circle') instanceof SVGElement",
  "[Object.getPrototypeOf(document.body) === HTMLBodyElement.prototype, Object.getPrototypeOf(HTMLDivElement) === HTMLElement]",
  "[String(document.body), Object.prototype.toString.call(document), Node.ELEMENT_NODE, document.body.TEXT_NODE]",
  "[Element.prototype.closest.call(document.body, 'html') === document.documentElement, HTMLElement.prototype.hasOwnProperty('click')]",
  "(Element.prototype.hi = function () { return this.tagName; }, HTMLInputElement.prototype.box = true, [document.body.hi(), document.createElement('input').box, 'box' in document.body])",
  "[new Image() instanceof HTMLImageElement, new Option('a') instanceof HTMLOptionElement, new Text('x').data, new Comment('y').data]",
  "[HTMLDivElement, () => new HTMLDivElement()].map((f) => { try { f(); } catch (e) { return e.name; } })",
  "(() => { const d = document.createElement('div'); d.foo = 1; d.bar = { a: 2 }; return [d.foo, d.bar.a, Object.keys(d).join('+'), 'foo' in d, delete d.foo, d.foo, 'foo' in d]; })()",
  "(() => { const d = document.createElement('div'), log = []; Object.defineProperty(d, 'size', { get() { return this === d ? 7 : 0; }, set(v) { log.push(v); }, configurable: true }); d.size = 3; return [d.size, log, Object.keys(d).length]; })()",
  "(() => { const d = document.createElement('div'), s = Symbol('k'); d[s] = 5; return [d[s], Object.getOwnPropertySymbols(d).length, Object.keys(d).length]; })()",
  "(() => { document.body.mark = 'm'; return [document.querySelector('body').mark, document.body.cloneNode().mark]; })()",
  "(() => { const d = document.createElement('p'); d.append(document.createTextNode('ab'), document.createComment('q')); d.firstChild.data += 'c'; d.lastChild.nodeValue = 'z'; return [d.innerHTML, d.firstChild.length, d.firstChild.nodeName, d.lastChild.nodeName, d.nodeValue]; })()",
  "(() => { document.body.innerHTML = '<p id=p>x<b>y</b><!--c--></p><template id=t><i>in</i></template>'; const p = document.querySelector('p'), t = document.querySelector('template'); return [p.cloneNode().outerHTML, p.cloneNode(true).outerHTML, p.firstChild.cloneNode().data, t.cloneNode(true).outerHTML, t.cloneNode().outerHTML, t.content.cloneNode(true).firstChild.outerHTML]; })()",
  "(() => { const a = document.createElement('a'); a.href = 'http://h/p'; return [String(a), 'x' + a]; })()",
  "(() => { const d = document.createElement('div'); d.lang = 'de'; d.tabIndex = 1; d.draggable = true; d.hidden = true; d.spellcheck = false; d.translate = false; d.popover = 'auto'; return d.outerHTML; })()",
  "(() => { const d = document.createElement('div'); d.hidden = true; d.hidden = false; d.popover = 'auto'; d.popover = null; return [d.outerHTML, d.hidden, d.tabIndex, d.popover]; })()",
  "(() => { const d = document.createElement('div'), t = document.createElement('td'), i = document.createElement('input'); d.hidden = 'until-found'; t.colSpan = 3; i.maxLength = 4; return [d.outerHTML, t.outerHTML, i.outerHTML]; })()",
  "[Object.is(1, 1), Object.isFrozen({}), Object.getOwnPropertyNames({ a: 1 })]",
  "[Object.getOwnPropertyNames(window).includes('HTMLDivElement'), 'HTMLTrackElement' in window, delete window.zork]"
];

const SCRIPTS = [
  "const name = 'n'; let status = 1, origin = 'o'; const parent = { p: 1 }; const setTimeout = () => 'own';",
  "out(name, status, origin, parent.p, setTimeout(), window.name === name, typeof window.setTimeout); status++; out(status, typeof focus, Document.name); name2 = 4; out(name2);",
  "out(self === window, status, parent === window.parent);"
];

export function main() {
  const page: any = window;
  page.out = (...values: any[]) => print(values.map(String).join(" "));
  const add = (text: string) => {
    const script = document.createElement("script");
    script.textContent = text;
    document.body.append(script);
  };
  for (const value of VALUES) {
    add("try { out(" + value + "); } catch (e) { out(e.name + ': ' + e.message); }");
  }
  for (const script of SCRIPTS) {
    add(script);
  }
}
