import type { browserProbes } from "./browser.ts";

const source = `const s=new window.ReadableStream<number>({start(c){c.enqueue(7);c.enqueue(9);c.close();}});`;
const reader = source + `const r=s.getReader();`;
const reject = (expr: string) =>
  `try{await ${expr};print('accepted');}catch(e){print(e instanceof Error?e.name:String(e));}`;
const cancel = `let reason='none';const s=new window.ReadableStream<number>({start(c){c.enqueue(4);},cancel(value){reason=value;}});`;

export function readableStreams({ run }: ReturnType<typeof browserProbes>) {
  const check = (name: string, body: string) => run(name, body, true);
  check(
    "ReadableStream",
    reader +
      `print(Object.prototype.toString.call(s),(await r.read()).value,(await r.read()).value,(await r.read()).done);`
  );
  check(
    "ReadableStream.prototype",
    source +
      `print(Object.getPrototypeOf(s)===window.ReadableStream.prototype,s.constructor===window.ReadableStream);`
  );
  check(
    "ReadableStream.locked",
    source +
      `print(s.locked);const r=s.getReader();print(s.locked);r.releaseLock();print(s.locked);`
  );
  check(
    "ReadableStream.getReader",
    reader +
      `print(r instanceof window.ReadableStreamDefaultReader);` +
      reject("s.getReader()") +
      `r.releaseLock();print((await s.getReader().read()).value);`
  );
  check(
    "ReadableStream.cancel",
    cancel +
      `await s.cancel('stopped');await s.cancel('again');print(reason,(await s.getReader().read()).done);`
  );
  check(
    "ReadableStream.tee",
    source +
      `const [a,b]=s.tee();const x=a.getReader(),y=b.getReader();print(s.locked,(await x.read()).value,(await x.read()).value,(await y.read()).value,(await x.read()).done);`
  );
  check(
    "ReadableStream.pipeTo",
    source +
      `const seen:number[]=[];await s.pipeTo(new window.WritableStream({write(n){seen.push(n);},close(){seen.push(0);}}));print(seen.join(),s.locked);`
  );
  check(
    "ReadableStream.pipeThrough",
    source +
      `const out=s.pipeThrough(new window.TransformStream<number,number>({transform(n,c){c.enqueue(n*2);}}));const r=out.getReader();print((await r.read()).value,(await r.read()).value,(await r.read()).done);`
  );
  for (const method of ["values", "[Symbol.asyncIterator]"]) {
    const it = method === "values" ? "s.values()" : "s[Symbol.asyncIterator]()";
    check(
      "ReadableStream." + method,
      source +
        `const it=${it};print(s.locked,(await it.next()).value,(await it.next()).value,(await it.next()).done,s.locked);`
    );
  }
  check(
    "ReadableStreamAsyncIterator.[Symbol.asyncIterator]",
    source +
      `const it=s.values();print(it===it[Symbol.asyncIterator](),(await it[Symbol.asyncIterator]().next()).value,(await it.next()).value);`
  );
  check(
    "ReadableStreamIteratorOptions.preventCancel",
    cancel +
      `const options:ReadableStreamIteratorOptions={preventCancel:true};const it=s.values(options);await it.return!();print(reason,s.locked,(await s.getReader().read()).value);`
  );
  check(
    "ReadableStreamDefaultReader",
    source +
      `const r=new window.ReadableStreamDefaultReader(s);print(s.locked,(await r.read()).value);` +
      reject("new window.ReadableStreamDefaultReader(s)")
  );
  check(
    "ReadableStreamDefaultReader.prototype",
    reader +
      `print(Object.getPrototypeOf(r)===window.ReadableStreamDefaultReader.prototype,Object.prototype.toString.call(r));`
  );
  check(
    "ReadableStreamDefaultReader.read",
    reader +
      `const a=r.read(),b=r.read();print((await b).value,(await a).value,(await r.read()).done);`
  );
  check(
    "ReadableStreamDefaultReader.releaseLock",
    reader +
      `await r.read();r.releaseLock();print(s.locked);` +
      reject("r.read()") +
      `print((await s.getReader().read()).value);`
  );
  check(
    "ReadableStreamGenericReader.cancel",
    cancel +
      `const r:ReadableStreamGenericReader=s.getReader();await r.cancel('done');print(reason,s.locked,await r.closed);`
  );
  check(
    "ReadableStreamGenericReader.closed",
    reader +
      `const generic:ReadableStreamGenericReader=r;const closed=generic.closed;print(closed===generic.closed);await r.read();await r.read();print(await closed);`
  );
  for (const kind of ["Value", "Done"]) {
    for (const prop of ["done", "value"]) {
      const done = kind === "Done";
      check(
        `ReadableStreamRead${kind}Result.${prop}`,
        reader +
          (done ? "await r.read();await r.read();" : "") +
          `const item=await r.read();if(item.done===${done}){const result:ReadableStreamRead${kind}Result<number>=item;print(result.${prop},Object.hasOwn(result,'${prop}'));}`
      );
    }
  }
  const ctl = `let c!:ReadableStreamDefaultController<number>;const s=new window.ReadableStream<number>({start(x){c=x;}},{highWaterMark:2});const r=s.getReader();`;
  const controller = (key: string, body: string) =>
    check("ReadableStreamDefaultController" + key, ctl + body);
  controller(
    "",
    `print(c instanceof window.ReadableStreamDefaultController,Object.prototype.toString.call(c));` +
      reject("Reflect.construct(window.ReadableStreamDefaultController,[])")
  );
  controller(
    ".prototype",
    `print(Object.getPrototypeOf(c)===window.ReadableStreamDefaultController.prototype,c.constructor===window.ReadableStreamDefaultController);`
  );
  controller(
    ".enqueue",
    `const pending=r.read();c.enqueue(4);c.enqueue(6);print((await pending).value,(await r.read()).value);`
  );
  controller(
    ".close",
    `c.enqueue(8);c.close();print((await r.read()).value,(await r.read()).done);` +
      reject("c.close()")
  );
  controller(
    ".error",
    `c.enqueue(1);c.error('failure');` + reject("r.read()") + reject("r.closed")
  );
  controller(
    ".desiredSize",
    `print(c.desiredSize);c.enqueue(1);c.enqueue(2);print(c.desiredSize);await r.read();print(c.desiredSize);c.error('stop');print(c.desiredSize);`
  );
  for (const name of ["UnderlyingDefaultSource", "UnderlyingSource"]) {
    const init = (key: string, field: string, body: string) =>
      check(
        name + "." + key,
        `const o:${name}<number>={${field}};const s=new window.ReadableStream<number>(o);` +
          body
      );
    init(
      "start",
      "start(c){if(!(c instanceof window.ReadableStreamDefaultController))throw Error('unexpected byte controller');c.enqueue(11);c.close();}",
      `const r=s.getReader();print((await r.read()).value,(await r.read()).done);`
    );
    init(
      "pull",
      "pull(c){if(!(c instanceof window.ReadableStreamDefaultController))throw Error('unexpected byte controller');c.enqueue(21);c.close();}",
      `const r=s.getReader();print((await r.read()).value,(await r.read()).done);`
    );
    init(
      "cancel",
      "cancel(reason){print(reason);}",
      `await s.cancel('cancelled');await s.cancel('twice');`
    );
    init(
      "type",
      `get type(){print('type');return undefined;}`,
      `print(s.getReader() instanceof window.ReadableStreamDefaultReader);`
    );
  }
}
