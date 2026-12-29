import type { browserProbes } from "./browser.ts";

const sink = `const log:string[]=[];const s=new window.WritableStream<number>({write(n){log.push(String(n));},abort(reason){log.push('abort:'+reason);},close(){log.push('closed');}});`;
const writer = sink + `const w=s.getWriter();`;
const reject = (expr: string) =>
  `try{await ${expr};print('accepted');}catch(e){print(e instanceof Error?e.name:String(e));}`;

export function writableStreams({ run }: ReturnType<typeof browserProbes>) {
  const check = (name: string, body: string) => run(name, body, true);
  check(
    "WritableStream",
    writer +
      `await w.write(4);await w.close();print(Object.prototype.toString.call(s),log.join());`
  );
  check(
    "WritableStream.prototype",
    sink +
      `print(Object.getPrototypeOf(s)===window.WritableStream.prototype,s.constructor===window.WritableStream);`
  );
  check(
    "WritableStream.locked",
    sink +
      `print(s.locked);const w=s.getWriter();print(s.locked);w.releaseLock();print(s.locked);`
  );
  check(
    "WritableStream.getWriter",
    writer +
      `print(w instanceof window.WritableStreamDefaultWriter);` +
      reject("s.getWriter()") +
      `w.releaseLock();print(s.getWriter()!==w);`
  );
  check(
    "WritableStream.close",
    writer +
      reject("s.close()") +
      `w.releaseLock();await s.close();print(log.join());` +
      reject("s.close()")
  );
  check(
    "WritableStream.abort",
    writer +
      reject(`s.abort('locked')`) +
      `w.releaseLock();await s.abort('stop');await s.abort('twice');print(log.join());`
  );
  check(
    "WritableStreamDefaultWriter",
    sink +
      `const w=new window.WritableStreamDefaultWriter(s);print(s.locked,Object.prototype.toString.call(w));` +
      reject("new window.WritableStreamDefaultWriter(s)")
  );
  const item = (key: string, body: string) =>
    check("WritableStreamDefaultWriter." + key, writer + body);
  item(
    "prototype",
    `print(Object.getPrototypeOf(w)===window.WritableStreamDefaultWriter.prototype,w.constructor===window.WritableStreamDefaultWriter);`
  );
  item(
    "write",
    `const a=w.write(1),b=w.write(2);await b;await a;print(log.join());await w.close();` +
      reject("w.write(3)")
  );
  item(
    "close",
    `const a=w.write(6);await w.close();await a;print(log.join(),w.desiredSize);` +
      reject("w.close()")
  );
  item(
    "abort",
    `await w.write(8);await w.abort('stop');print(log.join(),w.desiredSize);` +
      reject("w.closed")
  );
  item(
    "releaseLock",
    `const a=w.write(5);w.releaseLock();await a;print(s.locked,log.join());` +
      reject("w.write(1)") +
      `await s.close();`
  );
  item(
    "closed",
    `const p=w.closed;print(p===w.closed);await w.close();print(await p,log.join());`
  );
  item(
    "desiredSize",
    `print(w.desiredSize);const a=w.write(2);print(w.desiredSize);await a;print(w.desiredSize);await w.close();print(w.desiredSize);`
  );
  item(
    "ready",
    `const ready=w.ready;await ready;const a=w.write(4);const next=w.ready;print(next!==ready,w.desiredSize);await next;await a;print(w.desiredSize,log.join());`
  );
  const ctl = `let c!:WritableStreamDefaultController;const s=new window.WritableStream({start(x){c=x;}});const w=s.getWriter();`;
  check(
    "WritableStreamDefaultController",
    ctl +
      `print(c instanceof window.WritableStreamDefaultController,Object.prototype.toString.call(c));` +
      reject("Reflect.construct(window.WritableStreamDefaultController,[])")
  );
  check(
    "WritableStreamDefaultController.prototype",
    ctl +
      `print(Object.getPrototypeOf(c)===window.WritableStreamDefaultController.prototype,c.constructor===window.WritableStreamDefaultController);`
  );
  check(
    "WritableStreamDefaultController.signal",
    ctl +
      `const signal=c.signal;print(signal===c.signal,signal.aborted);await w.abort('abort');print(signal.aborted,signal.reason);`
  );
  check(
    "WritableStreamDefaultController.error",
    ctl + `c.error('sink');` + reject("w.closed") + reject("w.write(3)")
  );
  for (const [key, field, action] of [
    [
      "start",
      `start(c){print(c instanceof window.WritableStreamDefaultController);}`,
      `await s.close();`
    ],
    [
      "write",
      `write(n,c){print(n,c.signal.aborted);}`,
      `const w=s.getWriter();await w.write(42);await w.close();`
    ],
    [
      "abort",
      `abort(reason){print(reason);}`,
      `await s.abort('stop');await s.abort('again');`
    ],
    ["close", `close(){print('closed');}`, `await s.close();` + reject("s.close()")],
    ["type", `get type(){print('type');return undefined;}`, `print(s.locked);`]
  ]) {
    check(
      "UnderlyingSink." + key,
      `const sink:UnderlyingSink<number>={${field}};const s=new window.WritableStream(sink);` +
        action
    );
  }
  for (const name of ["ByteLengthQueuingStrategy", "CountQueuingStrategy"]) {
    const strategy = `const q=new window.${name}({highWaterMark:5});`;
    check(
      name,
      strategy +
        `const w=new window.WritableStream<Uint8Array>({},q).getWriter();const a=w.write(new Uint8Array(3));print(w.desiredSize);await a;print(w.desiredSize);`
    );
    check(
      name + ".prototype",
      strategy +
        `print(Object.getPrototypeOf(q)===window.${name}.prototype,Object.prototype.toString.call(q));`
    );
    check(
      name + ".highWaterMark",
      strategy +
        `print(q.highWaterMark,Reflect.set(q,'highWaterMark',10),q.highWaterMark);`
    );
    check(
      name + ".size",
      strategy +
        `const size=q.size;print(size===q.size,size(new Uint8Array(4)),size(new Uint8Array(0)));`
    );
  }
  check(
    "QueuingStrategyInit.highWaterMark",
    `const o:QueuingStrategyInit={highWaterMark:3};const q=new window.CountQueuingStrategy(o);o.highWaterMark=7;print(q.highWaterMark,new window.CountQueuingStrategy(o).highWaterMark);`
  );
  check(
    "QueuingStrategy.highWaterMark",
    `const o:QueuingStrategy<number>={highWaterMark:4};const w=new window.WritableStream<number>({},o).getWriter();o.highWaterMark=8;print(w.desiredSize,new window.WritableStream<number>({},o).getWriter().desiredSize);`
  );
  check(
    "QueuingStrategy.size",
    `const o:QueuingStrategy<string>={highWaterMark:5,size(value){return value.length;}};const w=new window.WritableStream<string>({},o).getWriter();const a=w.write('abc');print(w.desiredSize);await a;print(w.desiredSize);`
  );
}
