// The classes of the host have prototypes: instanceof, extends and constructor work.
import { print } from "ziran";

const CLASSES = [
  "Event('a')",
  "CustomEvent('a')",
  "PointerEvent('p')",
  "EventTarget()",
  "URL('http://a/b')",
  "URLSearchParams('a=1')",
  "Blob(['a'])",
  "Response('a')",
  "FormData()",
  "AbortController()",
  "MessageChannel()",
  "MutationObserver(() => {})",
  "DataTransfer()",
  "BroadcastChannel('a')",
  "Path2D()",
  "DOMParser()"
];

const SCRIPTS = [
  `{
    const a = new AbortController(), b = new AbortController(), log = [];
    const s = AbortSignal.any([a.signal, b.signal, a.signal]);
    const t = AbortSignal.any([s, b.signal]);
    a.signal.addEventListener('abort', () => {
      log.push(s.aborted, t.aborted);
      b.abort('two');
    });
    s.onabort = () => log.push('s');
    t.onabort = () => log.push('t');
    a.abort('one');
    out(log.join(), s.reason, t.reason, AbortSignal.any([]).aborted);
  }`,
  `{
    const a = AbortSignal.abort(null), b = AbortSignal.abort(2);
    out(AbortSignal.any([a, b]).reason === null, AbortSignal.any(new Set([b, a])).reason);
    try { AbortSignal.any([a, {}]); } catch (e) { out(e.name); }
  }`,
  `for (const delay of [-1, Infinity, NaN, 1e40]) {
    try { AbortSignal.timeout(delay); } catch (e) { out(e.name); }
  }`,
  `{
    const fake = new EventTarget();
    fake.aborted = false;
    try { fake.addEventListener('x', () => {}, {signal: fake}); } catch (e) { out(e.name); }
  }`,
  `{
    const s = new AbortController().signal;
    out(s instanceof AbortSignal, s instanceof EventTarget, s.constructor === AbortSignal,
        Object.getPrototypeOf(s) === AbortSignal.prototype, Object.getPrototypeOf(AbortSignal) === EventTarget);
  }`,
  `{
    const p = new MessageChannel().port1;
    out(p instanceof MessagePort, p instanceof EventTarget, p.constructor === MessagePort,
        Object.getPrototypeOf(p) === MessagePort.prototype, Object.getPrototypeOf(MessagePort) === EventTarget);
    p.close();
  }`,
  `for (const C of [AbortSignal, MessagePort]) {
    try { new C(); } catch (e) { out(C.name, e.name, e.message); }
  }`,
  `{
    const c = new AbortController(), s = c.signal;
    out(s.aborted, s.reason, s.onabort, typeof s.abort, s.throwIfAborted());
    let n = 0;
    s.onabort = () => n++;
    c.abort('first');
    c.abort('second');
    try { s.throwIfAborted(); } catch (e) { out(s.aborted, s.reason, e, n); }
  }`,
  `{
    const r = {}, s = AbortSignal.abort(r);
    out(s instanceof AbortSignal, s.aborted, s.reason === r,
        AbortSignal.abort().reason.name, AbortSignal.abort(null).reason === null);
  }`,
  `{
    const p = new MessageChannel().port1;
    let n = 0;
    p.addEventListener('x', () => n++);
    p.dispatchEvent(new Event('x'));
    MessagePort.prototype.start.call(p);
    MessagePort.prototype.close.call(p);
    out(n, typeof MessagePort.prototype.postMessage);
  }`,
  "class E extends Event { constructor() { super('x'); this.a = 1; } go() { return this.type; } }" +
    "const e = new E(); out(e.a, e.go(), e instanceof E, e instanceof Event);",
  "class T extends EventTarget { hi() { return 2; } } const t = new T(); let n = 0;" +
    "t.addEventListener('q', () => n++); t.dispatchEvent(new Event('q')); out(n, t.hi());",
  "class U extends URL { constructor(p) { super('http://h' + p); this.a = 1; }" +
    "get last() { return this.pathname + this.a; } }" +
    "const u = new U('/p'); out(u.last, String(u), u instanceof URL, u.nothing);",
  "class B extends Blob { constructor() { super(['abc']); this.a = 1; } twice() { return this.size * 2; } }" +
    "const b = new B(); out(b.a, b.twice());",
  "class F extends FormData { put(k, v) { this.append(k, v); return this; } }" +
    "out(new F().put('a', 'b').get('a'));",
  "class P extends URLSearchParams { q() { this.z = 2; return this.toString() + this.z; } }" +
    "out(new P('a=1').q());",
  "class D extends DOMParser { p(t) { return this.parseFromString(t, 'text/html').body.textContent; } }" +
    "out(new D().p('<p>x'));",
  "out(new PointerEvent('p') instanceof MouseEvent, new Event('e') instanceof MouseEvent);",
  // The prototype adds nothing to what a loop over an event finds.
  "const k = []; for (const x in new Event('a')) k.push(x); out(k.includes('constructor'));",
  // The host makes this event itself.
  "document.body.addEventListener('click', (e) => out(e instanceof MouseEvent, e.constructor.name));" +
    "document.body.click();"
];

// In a worker they work the same way.
const WORKER =
  "class X extends Event { go() { return 7; } } self.onmessage = (e) => {" +
  "const x = new X('q'); postMessage([x instanceof Event, x.go()," +
  "e instanceof MessageEvent, new URL('http://a') instanceof URL," +
  "new AbortController().signal instanceof AbortSignal," +
  "new MessageChannel().port1 instanceof MessagePort].join()); };";

export async function main() {
  const page: any = window;
  page.out = (...values: any[]) => print(values.map(String).join(" "));
  page.addEventListener("error", (event: any) => print("error " + event.message));
  const run = (text: string) => {
    const script = document.createElement("script");
    script.textContent = text;
    document.body.append(script);
  };
  for (const made of CLASSES) {
    const name = made.slice(0, made.indexOf("("));
    run(
      `{ const v = new ${made}; out(${name}.name, v instanceof ${name},` +
        `v.constructor === ${name}, Object.getPrototypeOf(v) === ${name}.prototype); }`
    );
  }
  SCRIPTS.forEach(run);
  const event = new CustomEvent("a"),
    url: any = new URL("http://a/b");
  print(event instanceof CustomEvent, event instanceof Event, url instanceof URL);
  print(url instanceof Blob);
  const timer = page.AbortSignal.timeout(0);
  print(timer.aborted);
  await new Promise<void>((done) => {
    timer.onabort = () => {
      print(timer.aborted, timer.reason.name);
      done();
    };
  });
  const reason = { cancelled: true };
  try {
    await fetch("data:,cancelled", { signal: page.AbortSignal.abort(reason) });
  } catch (error) {
    print(error === reason);
  }
  const source = new Blob([WORKER], { type: "text/javascript" });
  const worker: any = new Worker(URL.createObjectURL(source));
  await new Promise<void>((done) => {
    worker.onmessage = (answer: any) => {
      print(answer.data, answer instanceof MessageEvent);
      worker.terminate();
      done();
    };
    worker.postMessage(1);
  });
}
