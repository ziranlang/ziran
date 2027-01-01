// A worker gets values of classes that its own code never names, with their methods.
const ask = (code, value) =>
  new Promise((resolve) => {
    const body = `onmessage = (e) => { const a = e.data; postMessage(${code}); };`;
    const url = URL.createObjectURL(new Blob([body], { type: "text/javascript" }));
    const worker = new Worker(url);
    worker.onmessage = (e) => {
      worker.terminate();
      resolve(e.data);
    };
    worker.onerror = (e) => resolve(e.message);
    worker.postMessage(value);
  });
const bytes = new Uint8Array([1, 2, 3]);
console.log("view", await ask("a.length + a.slice(1)[0]", bytes));
console.log("floats", await ask("a.byteLength", new Float32Array(3)));
console.log("buffer", await ask("a.byteLength", bytes.buffer));
console.log("map", await ask("a.get('k') + a.size", new Map([["k", 1]])));
console.log("set", await ask("a.has(1)", new Set([1])));
console.log("big", await ask("typeof a + (a * 2n)", 2n ** 70n));
console.log("date", await ask("a.getTime() + String(a instanceof Date)", new Date(5)));
console.log("pattern", await ask("a.source + a.flags + 'xB'.replace(a, '')", /b/gi));
console.log(
  "own",
  await ask("/q/.test('q') + a.source + a.flags + a.test('b')", /b/gi)
);
const far = new RangeError("far", { cause: new Date(7) });
const told = "a.name + a.message + (a instanceof RangeError) + a.cause.getTime()";
console.log("error", await ask(told, far));
const stop = new DOMException("stop", "AbortError");
console.log("exception", await ask("a.name + a.message + a.code", stop));
// A worker with shared memory has a thread of its own, and packets carry its messages.
const shared = {
  memory: new SharedArrayBuffer(8),
  far,
  at: new Date(9),
  big: 3n,
  p: /c/y
};
const all =
  "[a.memory.byteLength, a.far.name, a.far.cause.getTime(), a.at, a.big, a.p]";
const back = await ask(all, shared);
console.log(
  "thread",
  back[0],
  back[1],
  back[2],
  back[3].getTime(),
  back[4] + 1n,
  back[5].flags
);
// Within one page.
const { port1, port2 } = new MessageChannel();
const sent = (value) =>
  new Promise((resolve) => {
    port2.onmessage = (e) => resolve(e.data);
    port1.postMessage(value);
  });
const loop = new TypeError("loop");
loop.cause = { loop, list: [1n, /d/m, new Date(3)] };
const same = await sent(loop);
console.log(
  "channel",
  same.name,
  same.message,
  same instanceof TypeError,
  same !== loop
);
console.log(
  "cause",
  same.cause.loop === same,
  same.cause.list.map(String).join().slice(0, 7)
);
for (const refused of [() => 1, Symbol("s"), new WeakMap()]) {
  try {
    port1.postMessage(refused);
    console.log("accepted");
  } catch (e) {
    console.log(e.name);
  }
}
port1.close();
