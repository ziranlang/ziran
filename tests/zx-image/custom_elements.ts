// Classes of a page that extend HTMLElement or a class of the host, and override members.
import { print } from "ziran";

const SCRIPTS = [
  "class A extends HTMLElement { constructor() { super(); this.n = 1; } connectedCallback() { this.n++; } hi() { return this.n; } } customElements.define('a-a', A); const a = new A(); document.body.append(a); window.out = [a.hi(), a instanceof A, a instanceof HTMLElement, a.localName, a.constructor === A];",
  "class B extends HTMLElement { static get observedAttributes() { return ['q']; } attributeChangedCallback(k, o, n) { this.log = [k, o, n]; } } customElements.define('b-b', B); const b = document.createElement('b-b'); b.setAttribute('q', '5'); window.out = b.log;",
  "class Base extends HTMLElement { go() { return 'base'; } } class C extends Base { go() { return super.go() + '+c'; } } customElements.define('c-c', C); document.body.innerHTML = '<c-c></c-c>'; const c = document.body.firstChild; window.out = [c.go(), c instanceof C, c instanceof Base];",
  "const mix = (S) => class extends S { get size() { return 9; } }; class D extends mix(HTMLElement) {} customElements.define('d-d', D); window.out = new D().size;",
  "class E extends HTMLElement { #v = 3; f = 4; get title() { return 'T' + this.#v; } set title(v) { this.#v = v; } remove() { super.remove(); return 'gone'; } } customElements.define('e-e', E); const e = new E(); document.body.append(e); e.title = 8; window.out = [e.title, e.f, Object.keys(e).join()];",
  "document.body.innerHTML = '<f-f z=1></f-f>'; class F extends HTMLElement { constructor() { super(); this.seen = this.getAttribute('z'); } } customElements.define('f-f', F); window.out = [document.body.firstChild.seen, customElements.get('f-f') === F, customElements.getName(F)];",
  "class G extends HTMLButtonElement { hi() { return 'g'; } } customElements.define('g-g', G, { extends: 'button' }); const g = document.createElement('button', { is: 'g-g' }); window.out = [new G().hi(), new G() instanceof HTMLButtonElement, new G().getAttribute('is'), g.hi && g.hi(), new G().outerHTML, g.outerHTML, g.cloneNode().outerHTML, g.cloneNode().hi(), document.createElement('p', { is: 'z-\"z' }).outerHTML]; g.setAttribute('is', 'q'); window.out.push(g.outerHTML);",
  "const d = document.createElement('div'); window.out = [d instanceof HTMLElement, String(d).length > 0, d.constructor === HTMLDivElement, document.createElement('button') instanceof HTMLButtonElement, d instanceof HTMLButtonElement, d.zork, document instanceof HTMLElement];",
  "try { new HTMLElement(); } catch (x) { window.out = [x.name, x.message.includes('Illegal constructor')]; }",
  "class H extends HTMLElement {} try { new H(); } catch (x) { window.out = [x.name, x.message.includes('Illegal constructor')]; }",
  "class I extends HTMLElement { constructor() { super(); this.kid = this.hasAttribute('k') ? 0 : 1; } remove() { super.remove(); return 'gone'; } } customElements.define('i-i', I); const i = new I(); document.body.append(i); window.out = [i.remove(), i.isConnected];",
  "class J extends Event { constructor() { super('j', { cancelable: true }); } preventDefault() { this.asked = 1; super.preventDefault(); } } const j = new J(); j.preventDefault(); window.out = [j.asked, j.defaultPrevented, Object.keys(new J()).includes('preventDefault')];",
  "class Bus extends EventTarget { log = []; addEventListener(t, f) { this.log.push(t); super.addEventListener(t, f); } dispatchEvent(e) { this.log.push('d'); return super.dispatchEvent(e); } } const u = new Bus(); u.addEventListener('k', () => u.log.push('heard')); u.dispatchEvent(new Event('k')); window.out = u.log.join();",
  "class L extends HTMLElement { addEventListener(t, f) { this.n = (this.n || 0) + 1; super.addEventListener(t, f); } setAttribute(k, v) { super.setAttribute(k, v + '!'); } } customElements.define('l-l', L); const l = new L(); let h = 0; l.addEventListener('click', () => h++); l.click(); l.setAttribute('a', 'b'); window.out = [l.n, h, l.getAttribute('a')];",
  "const t = new EventTarget(); let n = 0; EventTarget.prototype.addEventListener.call(t, 'x', () => n++); t.dispatchEvent(new Event('x')); let m; try { EventTarget.prototype.addEventListener.call({}, 'x', () => 1); } catch (x) { m = x.message; } window.out = [n, m];",
  "const o = new Event('a', { cancelable: true }); const pd = Event.prototype.preventDefault; pd.call(o); window.out = o.defaultPrevented;"
];

export function main() {
  const page: any = window;
  for (const text of SCRIPTS) {
    // Each script has names of its own.
    const script = document.createElement("script");
    script.textContent = "{" + text + "}";
    document.body.append(script);
    print(String(page.out));
    document.body.innerHTML = "";
  }
}
