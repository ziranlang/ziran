import type { browserProbes } from "./browser.ts";

const reject = (expr: string) =>
  `try{await ${expr};print('accepted');}catch(e){print(e instanceof Error?e.name:String(e));}`;
const start = `const t=new window.TransformStream<number,number>();`;
const reader = `const r=t.readable.getReader();const w=t.writable.getWriter();`;
const exchange =
  reader +
  `const pending=r.read();await w.write(6);print((await pending).value);await w.close();print((await r.read()).done);`;

export function transformStreams({ run }: ReturnType<typeof browserProbes>) {
  const check = (name: string, body: string) => run(name, body, true);
  check("TransformStream", start + exchange);
  check(
    "TransformStream.prototype",
    start +
      `print(Object.getPrototypeOf(t)===window.TransformStream.prototype,Object.prototype.toString.call(t));`
  );
  for (const key of ["readable", "writable"]) {
    const lock = key === "readable" ? "getReader" : "getWriter";
    const body = `const stream=t.${key};print(stream===t.${key},stream.locked);const handle=stream.${lock}();print(t.${key}.locked);handle.releaseLock();print(stream.locked);`;
    check("TransformStream." + key, start + body);
    check(
      "GenericTransformStream." + key,
      `const t:GenericTransformStream=new window.TextEncoderStream();` + body
    );
    check(
      "ReadableWritablePair." + key,
      `const t:ReadableWritablePair<number,number>=new window.TransformStream<number,number>();` +
        body +
        exchange
    );
  }
  const ctl =
    `let c!:TransformStreamDefaultController<number>;const t=new window.TransformStream<number,number>({start(x){c=x;}},{},{highWaterMark:2});` +
    reader;
  const controller = (key: string, body: string) =>
    check("TransformStreamDefaultController" + key, ctl + body);
  controller(
    "",
    `print(c instanceof window.TransformStreamDefaultController,Object.prototype.toString.call(c));` +
      reject("Reflect.construct(window.TransformStreamDefaultController,[])")
  );
  controller(
    ".prototype",
    `print(Object.getPrototypeOf(c)===window.TransformStreamDefaultController.prototype,c.constructor===window.TransformStreamDefaultController);`
  );
  controller(
    ".desiredSize",
    `print(c.desiredSize);c.enqueue(1);c.enqueue(2);print(c.desiredSize);await r.read();print(c.desiredSize);`
  );
  controller(
    ".enqueue",
    `c.enqueue(11);c.enqueue(13);print((await r.read()).value,(await r.read()).value);await w.close();` +
      reject("c.enqueue(3)")
  );
  controller(".error", `c.error('bad');` + reject("r.read()") + reject("w.closed"));
  controller(
    ".terminate",
    `c.enqueue(5);c.terminate();print((await r.read()).value,(await r.read()).done);` +
      reject("w.closed")
  );
  const transformer = (name: string, field: string, body: string) =>
    check(
      "Transformer." + name,
      `const tr:Transformer<number,number>={${field}};const t=new window.TransformStream(tr);` +
        body
    );
  transformer(
    "start",
    `start(c){c.enqueue(17);}`,
    reader +
      `print((await r.read()).value);await w.close();print((await r.read()).done);`
  );
  transformer("transform", `transform(value,c){c.enqueue(value*3);}`, exchange);
  transformer(
    "flush",
    `flush(c){c.enqueue(19);}`,
    reader + `await w.close();print((await r.read()).value,(await r.read()).done);`
  );
  for (const key of ["readableType", "writableType"]) {
    transformer(
      key,
      `get ${key}(){print('${key}');return undefined;}`,
      `print(t.readable.locked,t.writable.locked);` +
        reject(`Reflect.construct(window.TransformStream,[{${key}:'bytes'}])`)
    );
  }
  const target = `const to=new window.WritableStream<number>({abort(reason){print('abort',reason);},close(){print('close');}});`;
  const from = `const from=new window.ReadableStream<number>({cancel(reason){print('cancel',reason);}});`;
  // Each option is compared against its opposite in the same document.
  const option = (key: string, setup: string, after: string) =>
    check(
      "StreamPipeOptions." + key,
      `for(const flag of [true,false]){print(flag);${setup}const o:StreamPipeOptions={${key}:flag};${reject("from.pipeTo(to,o)")}${after}}`
    );
  option(
    "preventAbort",
    target +
      `const from=new window.ReadableStream<number>({start(c){c.error('source');}});`,
    `print(to.locked);`
  );
  option(
    "preventCancel",
    from + `const to=new window.WritableStream<number>({start(c){c.error('sink');}});`,
    `print(from.locked);`
  );
  option(
    "preventClose",
    target + `const from=new window.ReadableStream<number>({start(c){c.close();}});`,
    `print(to.locked);`
  );
  check(
    "StreamPipeOptions.signal",
    from +
      target +
      `const a=new window.AbortController();const o:StreamPipeOptions={signal:a.signal};const pending=from.pipeTo(to,o);a.abort('stop');` +
      reject("pending") +
      `print(from.locked,to.locked);`
  );
  for (const name of [
    "TextEncoderStream",
    "TextDecoderStream",
    "CompressionStream",
    "DecompressionStream"
  ]) {
    const text = name.startsWith("Text");
    const init = `const t=new window.${name}(${text ? "" : "'gzip'"});`;
    check(
      name + ".prototype",
      init +
        `print(Object.getPrototypeOf(t)===window.${name}.prototype,Object.prototype.toString.call(t));`
    );
    for (const key of ["readable", "writable"]) {
      const lock = key === "readable" ? "getReader" : "getWriter";
      check(
        name + "." + key,
        init +
          `const stream=t.${key};print(stream===t.${key},stream.locked);const handle=stream.${lock}();print(t.${key}.locked);handle.releaseLock();print(stream.locked);`
      );
    }
  }
  check(
    "TextEncoderStream",
    `const t=new window.TextEncoderStream();const bytes=new window.Response(t.readable).arrayBuffer();const w=t.writable.getWriter();await w.write('A\\uD83C');await w.write('\\uDF0D');await w.close();print(new Uint8Array(await bytes).join());`
  );
  check(
    "TextDecoderStream",
    `const t=new window.TextDecoderStream('utf-8',{fatal:true});const w=t.writable.getWriter();const r=t.readable.getReader();const pending=r.read();await w.write(new Uint8Array([226,130]));await w.write(new Uint8Array([172]));await w.close();print(t.encoding,(await pending).value,(await r.read()).done);`
  );
  check(
    "CompressionStream",
    `const t=new window.CompressionStream('gzip');const bytes=new window.Response(t.readable).arrayBuffer();const w=t.writable.getWriter();await w.write(new Uint8Array([65,66,67]));await w.close();const data=new Uint8Array(await bytes);print(data.slice(0,3).join(),data.slice(-4).join());`
  );
  // A final uncompressed DEFLATE block containing ABC, with LEN and NLEN.
  check(
    "DecompressionStream",
    `const t=new window.DecompressionStream('deflate-raw');const bytes=new window.Response(t.readable).arrayBuffer();const w=t.writable.getWriter();await w.write(new Uint8Array([1,3,0,252,255,65,66,67]));await w.close();print(new Uint8Array(await bytes).join());`
  );
}
