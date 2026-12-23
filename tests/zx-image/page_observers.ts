// What a MutationObserver learns of each change, and when.
import { print } from "ziran";

const STEPS = [
  ["{ childList: true }", "b.append('x', document.createElement('i'))"],
  ["{ childList: true }", "q.append('deep')"],
  ["{ childList: true, subtree: true }", "q.append('deep'); q.firstChild.remove()"],
  [
    "{ attributes: true }",
    "b.id = 'c'; b.id = 'b'; b.setAttribute('ID', 'b'); q.title = 'n'"
  ],
  [
    "{ attributes: true, attributeOldValue: true, subtree: true }",
    "b.title = 'one'; b.title = 'two'; b.removeAttribute('title'); b.removeAttribute('title'); q.classList.add('z')"
  ],
  [
    "{ attributeFilter: ['title', 'lang'] }",
    "b.title = 'x'; b.dir = 'rtl'; b.lang = 'de'; b.removeAttribute('title')"
  ],
  ["{ attributeOldValue: true }", "b.lang = 'fr'"],
  [
    "{ characterData: true, subtree: true }",
    "p.firstChild.data = '9'; p.firstChild.appendData('8')"
  ],
  [
    "{ characterDataOldValue: true, subtree: true }",
    "p.firstChild.data = '7'; p.firstChild.nodeValue = '6'; p.firstChild.splitText(0)"
  ],
  [
    "{ childList: true, attributes: true, characterData: true, subtree: true }",
    "b.innerHTML = '<p id=p>1</p>t<p id=q>2</p>'"
  ],
  ["{ childList: true, subtree: true }", "b.firstChild.replaceWith(b.lastChild)"],
  ["{ childList: true, subtree: true }", "b.textContent = 'only'"],
  ["{ childList: true, subtree: true }", "b.normalize(); b.append(''); b.normalize()"],
  ["{}", ""],
  ["{ subtree: true }", ""],
  ["undefined", ""],
  ["{ attributes: false, attributeOldValue: true }", ""],
  ["{ characterData: false, characterDataOldValue: true }", ""],
  ["{ childList: 0, attributes: 1 }", "b.id = 'b'"]
];

export function main() {
  document.body.innerHTML =
    "<div id=b class='u v u' data-x=1><p id=p>1</p>t<p id=q>2</p></div>";
  const page: any = window;
  page.show = (records: any) =>
    records
      .map((r: any) =>
        [
          r.type,
          r.target.nodeName,
          r.addedNodes.length,
          r.removedNodes.length,
          r.previousSibling && r.previousSibling.nodeName,
          r.nextSibling && r.nextSibling.nodeName,
          r.attributeName,
          r.attributeNamespace,
          r.oldValue
        ].join(",")
      )
      .join("; ");
  const run = (options: string, change: string) => {
    const script = document.createElement("script");
    script.textContent =
      "{ const b = document.getElementById('b'), p = document.getElementById('p'), q = document.getElementById('q'); const o = new MutationObserver(() => {}); try { o.observe(b, " +
      options +
      "); " +
      change +
      "; window.got = show(o.takeRecords()); } catch (e) { window.got = e.name + ': ' + e.message; } o.disconnect(); }";
    page.got = "nothing";
    document.head.append(script);
    print(options + " " + change + " => " + String(page.got));
  };
  for (const [options, change] of STEPS) {
    run(options, change);
  }
  const script = document.createElement("script");
  script.textContent = `{
    const b = document.getElementById('b'), log = [];
    const one = new MutationObserver((records, self) => log.push('one ' + show(records) + (self === one)));
    const two = new MutationObserver((records) => log.push('two ' + show(records)));
    one.observe(b, { attributes: true });
    one.observe(b, { childList: true });
    two.observe(b, { attributes: true });
    two.observe(document.head, { attributes: true });
    const alone = document.createElement('div');
    two.observe(alone, { childList: true });
    b.id = 'b2'; b.append('z'); document.head.title = 'h'; alone.append('x');
    try { one.observe(); } catch (e) { log.push(e.message); }
    try { one.observe({}); } catch (e) { log.push(e.message); }
    try { new MutationObserver(); } catch (e) { log.push(e.message); }
    try { new MutationObserver(5); } catch (e) { log.push(e.message); }
    log.push(String(one.takeRecords().length) + Object.prototype.toString.call(one) + (one instanceof MutationObserver) + typeof one.observe);
    b.id = 'b';
    Promise.resolve().then(() => log.push('promise'));
    b.append('y');
    window.later = () => log.join('\\n');
    log.push('end');
  }`;
  document.head.append(script);
  setTimeout(() => print(page.later()), 50);
}
