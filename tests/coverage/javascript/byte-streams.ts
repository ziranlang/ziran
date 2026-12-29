import type { browserProbes } from "./browser.ts";

const source = `let c!:ReadableByteStreamController;const s=new window.ReadableStream({type:'bytes',start(x){c=x;}},{highWaterMark:4});`;
const byob = source + `const r=s.getReader({mode:'byob'});`;
const request =
  byob + `const pending=r.read(new Uint8Array(6));const q=c.byobRequest!;`;
const reject = (expr: string) =>
  `try{await ${expr};print('accepted');}catch(e){print(e instanceof Error?e.name:String(e));}`;

export function byteStreams({ run }: ReturnType<typeof browserProbes>) {
  const check = (name: string, body: string) => run(name, body, true);
  const ctl = (key: string, body: string) =>
    check("ReadableByteStreamController" + key, source + body);
  ctl(
    "",
    `print(c instanceof window.ReadableByteStreamController,Object.prototype.toString.call(c));` +
      reject("Reflect.construct(window.ReadableByteStreamController,[])")
  );
  ctl(
    ".prototype",
    `print(Object.getPrototypeOf(c)===window.ReadableByteStreamController.prototype,c.constructor===window.ReadableByteStreamController);`
  );
  ctl(
    ".desiredSize",
    `print(c.desiredSize);c.enqueue(new Uint8Array(3));print(c.desiredSize);c.enqueue(new Uint8Array(2));print(c.desiredSize);await s.getReader().read();print(c.desiredSize);`
  );
  ctl(
    ".enqueue",
    `const a=new Uint8Array([1,2,3,4]);c.enqueue(a.subarray(1,3));const b=(await s.getReader().read()).value!;print(a.byteLength,b.byteOffset,b.join());`
  );
  ctl(
    ".close",
    `const r=s.getReader();c.enqueue(new Uint8Array([8]));c.close();print((await r.read()).value!.join(),(await r.read()).done);` +
      reject("c.close()")
  );
  ctl(
    ".error",
    `const r=s.getReader();const pending=r.read();c.error('bad data');` +
      reject("pending") +
      reject("r.closed")
  );
  ctl(
    ".byobRequest",
    `print(c.byobRequest===null);const r=s.getReader({mode:'byob'});const pending=r.read(new Uint8Array(3));const q=c.byobRequest!;print(q===c.byobRequest,q.view!.byteLength);q.respond(1);await pending;print(c.byobRequest===null);`
  );
  check(
    "ReadableStreamGetReaderOptions.mode",
    source +
      `const o:ReadableStreamGetReaderOptions={mode:'byob'};const r=s.getReader(o);print(r instanceof window.ReadableStreamBYOBReader);r.releaseLock();print(s.getReader() instanceof window.ReadableStreamDefaultReader);`
  );
  check(
    "ReadableStreamBYOBReader",
    source +
      `const r=new window.ReadableStreamBYOBReader(s);print(s.locked,Object.prototype.toString.call(r));` +
      reject("new window.ReadableStreamBYOBReader(new window.ReadableStream())")
  );
  check(
    "ReadableStreamBYOBReader.prototype",
    byob +
      `print(Object.getPrototypeOf(r)===window.ReadableStreamBYOBReader.prototype,r.constructor===window.ReadableStreamBYOBReader);`
  );
  check(
    "ReadableStreamBYOBReader.read",
    byob +
      `c.enqueue(new Uint8Array([3,4,5]));c.close();const a=new Uint8Array(2);const first=await r.read(a);const next=await r.read(new Uint8Array(2));print(a.byteLength,first.value!.join(),next.value!.join(),(await r.read(new Uint8Array(1))).done);`
  );
  check(
    "ReadableStreamBYOBReader.releaseLock",
    byob +
      `const pending=r.read(new Uint8Array(3));r.releaseLock();print(s.locked);` +
      reject("pending") +
      `c.enqueue(new Uint8Array([6]));print((await s.getReader().read()).value![0]);`
  );
  check(
    "ReadableStreamBYOBReaderReadOptions.min",
    byob +
      `const options:ReadableStreamBYOBReaderReadOptions={min:3};const pending=r.read(new Uint8Array(4),options);c.enqueue(new Uint8Array([1,2]));c.enqueue(new Uint8Array([3]));print((await pending).value!.join());` +
      reject("r.read(new Uint8Array(2),options)")
  );
  const req = (key: string, body: string) =>
    check("ReadableStreamBYOBRequest" + key, request + body);
  req(
    "",
    `print(q instanceof window.ReadableStreamBYOBRequest,Object.prototype.toString.call(q));q.respond(1);await pending;` +
      reject("Reflect.construct(window.ReadableStreamBYOBRequest,[])")
  );
  req(
    ".prototype",
    `print(Object.getPrototypeOf(q)===window.ReadableStreamBYOBRequest.prototype,q.constructor===window.ReadableStreamBYOBRequest);q.respond(1);await pending;`
  );
  req(
    ".view",
    `const a=q.view!;print(a instanceof Uint8Array,a.byteLength);new Uint8Array(a.buffer)[0]=31;q.respond(1);print(q.view===null,(await pending).value![0]);`
  );
  req(
    ".respond",
    reject("q.respond(7)") +
      `q.respond(2);print((await pending).value!.byteLength);` +
      reject("q.respond(1)")
  );
  req(
    ".respondWithNewView",
    `const a=new Uint8Array(q.view!.buffer,0,3);a.set([1,3,5]);q.respondWithNewView(a);print((await pending).value!.join(),q.view===null);`
  );
  for (const name of ["UnderlyingByteSource", "UnderlyingSource"]) {
    const type = name === "UnderlyingByteSource" ? name : name + "<Uint8Array>";
    check(
      name + ".autoAllocateChunkSize",
      `const o:${type}={type:'bytes',autoAllocateChunkSize:8,pull(c){if(!(c instanceof window.ReadableByteStreamController))throw Error('expected bytes');const q=c.byobRequest!;print(q.view!.byteLength);q.respond(3);c.close();}};const r=new window.ReadableStream(o).getReader();print((await r.read()).value!.byteLength);`
    );
  }
  const init = (key: string, body: string, end: string) =>
    check(
      "UnderlyingByteSource." + key,
      `const o:UnderlyingByteSource={type:'bytes',${body}};const s=new window.ReadableStream(o);` +
        end
    );
  init(
    "type",
    "",
    `print(s.getReader({mode:'byob'}) instanceof window.ReadableStreamBYOBReader);`
  );
  init(
    "cancel",
    `cancel(reason){print(reason);}`,
    `await s.cancel('stop');await s.cancel('again');`
  );
  init(
    "start",
    `start(c){c.enqueue(new Uint8Array([4,2]));c.close();}`,
    `print((await s.getReader().read()).value!.join());`
  );
  init(
    "pull",
    `pull(c){const q=c.byobRequest!;new Uint8Array(q.view!.buffer)[0]=7;q.respond(1);c.close();}`,
    `print((await s.getReader({mode:'byob'}).read(new Uint8Array(2))).value!.join());`
  );
}
