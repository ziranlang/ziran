import type { browserProbes } from "./browser.ts";

type Browser = ReturnType<typeof browserProbes>;
const source = `const m=new window.MediaSource();`;
const mime = `'video/webm; codecs="vp8"'`;
const add = `const b=m.addSourceBuffer(${mime});`;
const reject = (expr: string) =>
  `try{${expr};print('accepted');}catch(err){print((err as Error).name);}`;
// An object URL makes the browser open a real in-memory MediaSource. It is
// detached at the end of every fixture, even when the operation throws.
const attach =
  source +
  `const video=document.createElement('video');const url=window.URL.createObjectURL(m);const opened=new Promise<void>(resolve=>m.addEventListener('sourceopen',()=>resolve(),{once:true}));video.src=url;try{await opened;`;
const release = `}finally{video.removeAttribute('src');video.load();window.URL.revokeObjectURL(url);}`;

export function mediaSource(browser: Browser) {
  const { run, group } = browser;
  const open = (name: string, body: string) => run(name, attach + body + release, true);
  run(
    "MediaSource",
    source +
      `print(m instanceof window.EventTarget,Object.prototype.toString.call(m),m.readyState);`
  );
  group("MediaSource", source, {
    prototype: `print(Object.getPrototypeOf(m)===window.MediaSource.prototype,Object.getPrototypeOf(window.MediaSource.prototype)===window.EventTarget.prototype);`,
    isTypeSupported: `print(window.MediaSource.isTypeSupported(${mime}),window.MediaSource.isTypeSupported('video/unsupported'),window.MediaSource.isTypeSupported(''));`,
    canConstructInDedicatedWorker: `print(window.MediaSource.canConstructInDedicatedWorker,Reflect.set(window.MediaSource,'canConstructInDedicatedWorker',false));`
  });
  open(
    "MediaSource.duration",
    `print(Number.isNaN(m.duration));m.duration=4.5;print(m.duration);` +
      reject("m.duration=-1")
  );
  open(
    "MediaSource.readyState",
    `print(m.readyState);m.endOfStream();print(m.readyState);`
  );
  open(
    "MediaSource.sourceBuffers",
    `const list=m.sourceBuffers;${add}print(list===m.sourceBuffers,list.length,list[0]===b);m.removeSourceBuffer(b);print(list.length);`
  );
  open(
    "MediaSource.activeSourceBuffers",
    `const list=m.activeSourceBuffers;${add}print(list===m.activeSourceBuffers,list!==m.sourceBuffers,list.length,m.sourceBuffers.length);`
  );
  open(
    "MediaSource.addSourceBuffer",
    add +
      `print(b instanceof window.SourceBuffer,m.sourceBuffers.length);` +
      reject("m.addSourceBuffer('video/unsupported')")
  );
  open(
    "MediaSource.removeSourceBuffer",
    add +
      `m.removeSourceBuffer(b);print(m.sourceBuffers.length);` +
      reject("m.removeSourceBuffer(b)")
  );
  open(
    "MediaSource.endOfStream",
    `const ended=new Promise<Event>(resolve=>m.addEventListener('sourceended',resolve,{once:true}));m.endOfStream();print(m.readyState,(await ended).type);` +
      reject("m.endOfStream()")
  );
  open(
    "MediaSource.setLiveSeekableRange",
    `m.duration=Infinity;m.setLiveSeekableRange(2,6);print(video.seekable.length,video.seekable.start(0),video.seekable.end(0));` +
      reject("m.setLiveSeekableRange(4,2)")
  );
  open(
    "MediaSource.clearLiveSeekableRange",
    `m.duration=Infinity;m.setLiveSeekableRange(1,4);print(video.seekable.length);m.clearLiveSeekableRange();print(video.seekable.length);`
  );
  const list = source + "const list=m.sourceBuffers;";
  run(
    "SourceBufferList",
    list +
      `print(list instanceof window.SourceBufferList,list instanceof window.EventTarget,Object.prototype.toString.call(list));`
  );
  run(
    "SourceBufferList.prototype",
    list +
      `print(Object.getPrototypeOf(list)===window.SourceBufferList.prototype,Object.getPrototypeOf(window.SourceBufferList.prototype)===window.EventTarget.prototype);`
  );
  open(
    "SourceBufferList.length",
    `const list=m.sourceBuffers;print(list.length);${add}print(list.length,Reflect.set(list,'length',3));m.removeSourceBuffer(b);print(list.length);`
  );
  open(
    "SourceBufferList.[Symbol.iterator]",
    add +
      `const it=m.sourceBuffers[Symbol.iterator]();print(it.next().value===b,it.next().done);`
  );
  const buffer = (key: string, body: string) => open("SourceBuffer." + key, add + body);
  open(
    "SourceBuffer",
    add +
      `print(b instanceof window.EventTarget,Object.prototype.toString.call(b));` +
      reject("Reflect.construct(window.SourceBuffer,[])")
  );
  buffer(
    "prototype",
    `print(Object.getPrototypeOf(b)===window.SourceBuffer.prototype,Object.getPrototypeOf(window.SourceBuffer.prototype)===window.EventTarget.prototype);`
  );
  buffer(
    "mode",
    `print(b.mode);b.mode='sequence';print(b.mode);b.mode='segments';print(b.mode);`
  );
  buffer(
    "timestampOffset",
    `print(b.timestampOffset);b.timestampOffset=-1.5;print(b.timestampOffset);` +
      reject("b.timestampOffset=Infinity")
  );
  buffer(
    "appendWindowStart",
    `print(b.appendWindowStart);b.appendWindowStart=1.5;print(b.appendWindowStart);` +
      reject("b.appendWindowStart=-1")
  );
  buffer(
    "appendWindowEnd",
    `print(b.appendWindowEnd);b.appendWindowEnd=3;b.appendWindowStart=2;print(b.appendWindowEnd);` +
      reject("b.appendWindowEnd=1")
  );
  buffer(
    "buffered",
    `print(b.buffered.length);${reject("b.buffered.start(0)")}m.removeSourceBuffer(b);${reject("void b.buffered")}`
  );
  buffer(
    "abort",
    `b.appendWindowStart=2;b.appendWindowEnd=5;b.abort();print(b.appendWindowStart,b.appendWindowEnd,b.updating);m.removeSourceBuffer(b);` +
      reject("b.abort()")
  );
  buffer(
    "changeType",
    `b.changeType(${mime});print(b.mode,b.updating);` +
      reject("b.changeType('video/unsupported')")
  );
  buffer(
    "updating",
    `print(b.updating);b.appendBuffer(new Uint8Array(0));print(b.updating);b.abort();print(b.updating);`
  );
  buffer(
    "appendBuffer",
    `const seen:string[]=[];b.onupdatestart=()=>seen.push('start');b.onupdate=()=>seen.push('update');const done=new Promise<void>(resolve=>b.onupdateend=()=>resolve());b.appendBuffer(new Uint8Array(0));${reject("b.appendBuffer(new Uint8Array(0))")}await done;print(seen.join(),b.updating);`
  );
  buffer(
    "remove",
    `m.duration=5;${reject("b.remove(-1,2)")}const done=new Promise<void>(resolve=>b.onupdateend=()=>resolve());b.remove(1,2);print(b.updating);await done;print(b.updating,b.buffered.length);`
  );
  for (const [owner, obj, setup, types] of [
    ["MediaSource", "m", "", "sourceopen sourceended sourceclose"],
    [
      "SourceBufferList",
      "list",
      "const list=m.sourceBuffers;",
      "addsourcebuffer removesourcebuffer"
    ],
    ["SourceBuffer", "b", add, "abort error update updateend updatestart"]
  ]) {
    const check = (key: string, body: string) =>
      owner === "SourceBuffer"
        ? open(owner + "." + key, setup + body)
        : run(owner + "." + key, source + setup + body);
    for (const type of types.split(" ")) {
      const fire = `${obj}.dispatchEvent(new window.Event('${type}'));`;
      check(
        "on" + type,
        `let count=0;${obj}.on${type}=ev=>{if(ev.target===${obj})count++;};${fire}${obj}.on${type}=null;${fire}print(count);`
      );
      const body = `${obj}.addEventListener('${type}',(ev:${owner}EventMap['${type}'])=>print(ev.type,ev.target===${obj},ev.bubbles),{once:true});${fire}`;
      if (owner === "SourceBuffer") {
        open(owner + "EventMap." + type, setup + body);
      } else {
        run(owner + "EventMap." + type, source + setup + body);
      }
    }
    const type = types.split(" ")[0];
    const listen = `let n=0;const hit=()=>{n++;};${obj}.addEventListener('${type}',hit);`;
    const fire = `${obj}.dispatchEvent(new window.Event('${type}'));print(n);`;
    check(
      "addEventListener",
      listen + `${obj}.addEventListener('${type}',hit);` + fire
    );
    check(
      "removeEventListener",
      listen + fire + `${obj}.removeEventListener('${type}',hit);` + fire
    );
  }
}
