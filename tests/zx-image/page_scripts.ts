// The scripts of a page are JavaScript: no types are checked, as in a browser.
import { print } from "ziran";

const SCRIPTS = [
  // A field that only the constructor names, and an old-style constructor.
  "class A { constructor() { this.a = 1; } } out(new A().a);",
  "function K() { this.a = 1; } K.prototype.go = function () { return this.a + 1; };" +
    "const k = new K(); out(k.go(), k instanceof K);",
  "let x = 1; x = 'a'; out(x, [1, 2].foo, 'a' * 2, typeof jQuery);",
  "function f(a, b) { return [a, b]; } out(f(1).length);",
  "const mix = (B) => class extends B { hi() { return 1; } };" +
    "class C extends mix(Object) {} out(new C().hi());",
  "out(this === window);",
  "const b = document.createElement('button');" +
    "b.onclick = function () { out('handler', this === b); };" +
    "b.addEventListener('click', function () { out('listener', this === b); }); b.click();",
  "class X extends HTMLElement { constructor() { super(); this.n = 4; }" +
    "  connectedCallback() { out(this instanceof X, this instanceof HTMLElement, this.n); } }" +
    "customElements.define('x-a', X); document.body.append(new X());",
  // Variables and functions at the top belong to the window, for later scripts too.
  "var count = 1; function up() { return ++count; } let own = 1;",
  "out(up(), count, window.count, typeof own); fresh = 3; out(window.fresh);",
  // Later scripts see the other names too, but the window does not have them.
  "own += 1; out(own, 'own' in window, window.own);",
  "const fixed = [1]; let { p, q: [r] } = { p: 2, q: [3] }; const plus = () => ++p;" +
    "class Shape { area() { return p * r; } } function peek() { return late; }",
  "out(fixed[0], p, r, new Shape().area(), plus(), p);" +
    "try { fixed = 2; } catch (e) { out(e.name, fixed); }",
  "try { peek(); } catch (e) { out(e.name); } let late = 1; out(peek());",
  // A name that a script has already stops the next one before it starts.
  "out('never'); let fine = 1, own = 5;",
  "var own;",
  "function own() {}",
  "out(own, typeof fine); { let own = 6; out(own); } (own) => own;",
  "window.kept = null;",
  "var kept, fresh2; out(kept, fresh2, 'fresh2' in window);",
  "try { nowhere; } catch (e) { out(e.name); }",
  // The page goes on after an error, and its listener gets it.
  "throw new Error('lost');",
  "out('end');"
];

export function main() {
  const page: any = window;
  page.out = (...values: any[]) => print(values.map(String).join(" "));
  window.addEventListener("error", (event: any) => {
    // Browsers put different words before the message.
    print("error event " + /(Identifier|lost).*$/.exec(event.message)![0]);
    event.preventDefault();
  });
  for (const text of SCRIPTS) {
    const script = document.createElement("script");
    script.textContent = text;
    document.body.append(script);
  }
}
Reflect.defineProperty(
  new Proxy({}, { defineProperty: () => (console.log("defined"), true) }),
  "a",
  { value: 1 }
);
