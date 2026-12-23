// The members of a page's window that belong to the language or tell about the screen,
// and those of a worker's global object.
import { print } from "ziran";

const TESTS = [
  "window.parseInt('5') + window.Math.max(1, 2) + self.Number('3') + frames.JSON.stringify([1])",
  "new window.Map([[1, 2]]).size + new globalThis.Date(0).getTime()",
  "[window.Object === Object, window.Array === Array, window.Promise === Promise, window.console === console, window.escape === escape, window.Intl === Intl].join()",
  "['Map', 'Math', 'console', 'escape', 'NaN', 'undefined', 'crypto', 'screen', 'scrollTo', 'nothingHere'].map((n) => n in window).join()",
  "['Map', 'screen', 'parseFloat'].map((n) => window.hasOwnProperty(n)).join()",
  "(() => { const d = Object.getOwnPropertyDescriptor(window, 'WeakMap'); return [typeof d.value, d.writable, d.enumerable, d.configurable].join(); })()",
  "[window.NaN, window.Infinity, window.undefined].join()",
  "(() => { const old = window.isNaN; window.isNaN = () => 'mine'; const got = window.isNaN(5); window.isNaN = old; return got + window.isNaN('x'); })()",
  "escape('ä b') + unescape('%E4%20b')",
  "window.encodeURIComponent('ä b') + window.decodeURI('%C3%A4')",
  "['NaN', 'undefined', 'Set'].map((n) => { const d = Object.getOwnPropertyDescriptor(window, n); return [d.writable, d.enumerable, d.configurable].join(); }).join('|')",
  "typeof window.TextEncoder + new window.TextEncoder().encode('ä').length",
  "Object.keys(window).includes('Map')",
  "crypto.randomUUID().length + '' + /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/.test(crypto.randomUUID())",
  "crypto.randomUUID() === crypto.randomUUID()",
  "(() => { const a = new Uint32Array(4); return (crypto.getRandomValues(a) === a) + '' + a.some((x) => x > 0) + crypto.getRandomValues(new Uint8Array(1000)).some((x, i) => i > 900 && x > 0); })()",
  "crypto.getRandomValues()",
  "crypto.getRandomValues(new Float32Array(1))",
  "crypto.getRandomValues(new Uint8Array(65537))",
  "crypto.getRandomValues(5)",
  "crypto.getRandomValues(new Uint8Array(0)).length",
  "window.crypto === crypto",
  "[window.devicePixelRatio, scrollX, pageXOffset, scrollY, window.name, window.status, typeof screen.width, screen.colorDepth, screen.availLeft, window.clientInformation === navigator, visualViewport.scale, visualViewport.width === innerWidth].join('|')",
  "(() => { window.name = 5; const n = window.name; window.name = ''; return typeof n + n; })()",
  "[typeof window.alert, typeof window.prompt, typeof window.close, typeof window.focus, typeof window.moveTo, window.blur(), window.focus()].join()",
  "(() => { b.style.height = '3000px'; scrollTo(0, 100); const one = scrollY; scrollBy(0, 50); const two = scrollY; scrollTo({ top: 20 }); const three = window.pageYOffset; scrollBy({ top: 5, left: 0 }); const four = scrollY; scrollTo(0, -5); const five = scrollY; scrollTo(0, 1e9); const six = scrollY > 2000; scrollTo(0, 0); return [one, two, three, four, five, six, scrollY].join(); })()",
  "(() => { scrollTo(0, 70); return Math.round(visualViewport.pageTop) + '' + Math.round(b.getBoundingClientRect().top < 0); })()",
  "(scrollTo(0, 0), 1)",
  "requestIdleCallback()",
  "requestIdleCallback(5)",
  "reportError()",
  "typeof requestIdleCallback(() => 1)",
  "cancelIdleCallback(12345)"
];

// A worker has the names of the language too.
const WORKER =
  "const names = 'Math parseInt console crypto Map escape TextEncoder Object JSON isNaN'.split(' '); postMessage(names.map((n) => n + ' ' + typeof self[n] + ' ' + (n in self)).join()); postMessage([self.Map === Map, self.parseFloat('2.5x'), globalThis.Math.max(1, 5), self.crypto.randomUUID().length, Object.keys(self).includes('Set')].join()); self.isNaN = () => 'mine'; postMessage(self.isNaN(1)); postMessage(typeof self.nothingHere + ' last');";

function work() {
  const worker: any = new Worker(URL.createObjectURL(new Blob([WORKER])));
  worker.onerror = (event: any) => print("worker error " + event.message);
  worker.onmessage = (event: any) => {
    print(event.data);
    if (String(event.data).endsWith("last")) {
      worker.terminate();
    }
  };
}

export function main() {
  document.body.innerHTML = "<div id=b></div>";
  const page: any = window;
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
  const script = document.createElement("script");
  script.textContent = `{
    const log = [];
    window.later = () => log.join();
    addEventListener("error", (event) => { log.push("error " + event.message + (event.error instanceof RangeError)); event.preventDefault(); });
    document.addEventListener("scroll", () => log.push("scroll " + scrollY));
    scrollTo(0, 30);
    requestIdleCallback((d) => log.push(["idle", d.didTimeout, d.timeRemaining() > 0, d.timeRemaining() <= 50].join(" ")));
    cancelIdleCallback(requestIdleCallback(() => log.push("never")));
    reportError(new RangeError("mine"));
  }`;
  document.head.append(script);
  setTimeout(() => {
    print(page.later().split(",").sort().join());
    work();
  }, 300);
}
