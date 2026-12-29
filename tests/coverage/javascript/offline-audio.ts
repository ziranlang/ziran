import { audioGraph } from "./audio-graph.ts";
import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

type Browser = ReturnType<typeof browserProbes>;
// Power-of-two frame times keep scheduled changes on exact sample boundaries.
// Nothing is connected to a live audio device.
const context = "const c=new OfflineAudioContext(2,256,8192);";
const reject = (body: string) =>
  `try{${body};print('accepted')}catch(e){print((e as Error).name)}`;

function brand(
  { run }: Browser,
  type: string,
  expr: string,
  parent: string,
  setup = context
) {
  run(
    type,
    setup +
      `const x=${expr};print(x instanceof ${type},x instanceof ${parent},Object.prototype.toString.call(x));`
  );
  run(
    type + ".prototype",
    setup +
      `const p=${type}.prototype;print(p.constructor===${type},Object.getPrototypeOf(p)===${parent}.prototype,p.isPrototypeOf(${expr}));`
  );
}

export function offlineAudio(p: Probes) {
  const browser = browserProbes(p);
  buffers(browser);
  contexts(browser);
  audioGraph(p);
}

function buffers(browser: Browser) {
  const { run, group } = browser;
  const make = "new AudioBuffer({length:4,sampleRate:8192,numberOfChannels:2})";
  const setup = `const b=${make};`;
  brand(browser, "AudioBuffer", make, "Object", "");
  group("AudioBuffer", setup, {
    duration: `print(b.duration,b.duration*b.sampleRate,Reflect.set(b,'duration',1));`,
    sampleRate: `print(b.sampleRate,Reflect.set(b,'sampleRate',48000),b.sampleRate);`,
    length: `print(b.length,b.getChannelData(1).length,Reflect.set(b,'length',2));`,
    numberOfChannels: `print(b.numberOfChannels,b.getChannelData(0)!==b.getChannelData(1));${reject("b.getChannelData(b.numberOfChannels)")}`,
    getChannelData: `const a=b.getChannelData(1);a[2]=-0.5;print(a instanceof Float32Array,a===b.getChannelData(1),b.getChannelData(1).join(),b.getChannelData(0).join());${reject("b.getChannelData(-1)")}${reject("b.getChannelData.call(Object.create(AudioBuffer.prototype),0)")}print(b.getChannelData(4294967297)===a);`,
    copyFromChannel: `b.getChannelData(1).set([1,2,3,4]);const a=new Float32Array([9,9,9,9,9]);b.copyFromChannel(a.subarray(1,4),1,2);print(a.join());b.copyFromChannel(a,0,4);print(a.join());const channel=b.getChannelData(1);b.copyFromChannel(channel.subarray(0,3),1,1);print(channel.join());b.copyFromChannel(new Float32Array(0),2);${reject("b.copyFromChannel(a,2)")}${reject("b.copyFromChannel(new Float32Array(new ArrayBuffer(4,{maxByteLength:8})),0)")}`,
    copyToChannel: `const a=new Float32Array([8,1,2,3,4]);b.copyToChannel(a.subarray(1),1,2);a[1]=99;print(b.getChannelData(1).join(),b.getChannelData(0).join());b.copyToChannel(a,1,4);print(b.getChannelData(1).join());const channel=b.getChannelData(1);channel.set([1,2,3,4]);b.copyToChannel(channel.subarray(0,3),1,1);print(channel.join());${reject("b.copyToChannel(a,2)")}${reject("Reflect.apply(b.copyToChannel,b,[new Float64Array(1),0])")}`
  });
  for (const type of ["AudioBuffer", "OfflineAudioContext"]) {
    const create = (opts: string) => `new ${type}({${opts}})`;
    const channels =
      type === "AudioBuffer" ? "numberOfChannels" : "destination.channelCount";
    group(type + "Options", "", {
      length: `const seen:string[]=[];const a=${create("get length(){seen.push('length');return 257.5},get numberOfChannels(){seen.push('channels');return 1},get sampleRate(){seen.push('rate');return 8192}")};print(a.length,seen.join());${reject(create("length:0,sampleRate:8192"))}`,
      numberOfChannels: `print(${create("length:4,sampleRate:8192")}.${channels},${create("numberOfChannels:3,length:4,sampleRate:8192")}.${channels});${reject(create("numberOfChannels:0,length:4,sampleRate:8192"))}${reject(create("numberOfChannels:33,length:4,sampleRate:8192"))}`,
      sampleRate: `for(const rate of [3000,44100,768000])print(${create("length:10,sampleRate:rate")}.sampleRate);for(const rate of [2999,768001,Infinity]){${reject(create("length:10,sampleRate:rate"))}}`
    });
  }
  const event =
    setup + `const e=new OfflineAudioCompletionEvent('complete',{renderedBuffer:b});`;
  brand(browser, "OfflineAudioCompletionEvent", "e", "Event", event);
  run(
    "OfflineAudioCompletionEvent.renderedBuffer",
    event +
      `print(e.renderedBuffer===b,e.renderedBuffer.length,Reflect.set(e,'renderedBuffer',null));`
  );
  run(
    "OfflineAudioCompletionEventInit.renderedBuffer",
    event +
      `b.getChannelData(0)[2]=0.5;print(e.renderedBuffer.getChannelData(0)[2]);${reject("Reflect.construct(OfflineAudioCompletionEvent,['complete',{renderedBuffer:Object.create(AudioBuffer.prototype)}])")}${reject("Reflect.construct(OfflineAudioCompletionEvent,['complete',{}])")}`
  );
}

function contexts(browser: Browser) {
  const { run, group } = browser;
  brand(browser, "OfflineAudioContext", "c", "BaseAudioContext");
  brand(browser, "BaseAudioContext", "c", "EventTarget");
  brand(browser, "AudioDestinationNode", "c.destination", "AudioNode");
  const dest = context + `const d:AudioNode=c.destination;`;
  run(
    "AudioNode",
    dest +
      `print(d instanceof AudioNode,d instanceof EventTarget);try{Reflect.construct(AudioNode,[])}catch(e){print((e as Error).name)}`
  );
  group("AudioNode", dest, {
    prototype: `const proto=AudioNode.prototype;print(proto.constructor===AudioNode,Object.getPrototypeOf(proto)===EventTarget.prototype,proto.isPrototypeOf(d));`,
    channelCount: `print(d.channelCount);d.channelCount=3;print(d.channelCount);for(const count of [0,33]){try{d.channelCount=count}catch(e){print((e as Error).name,d.channelCount)}}`,
    channelCountMode: `print(d.channelCountMode);d.channelCountMode='clamped-max';print(d.channelCountMode);d.channelCountMode='max';print(d.channelCountMode);`,
    channelInterpretation: `print(d.channelInterpretation);d.channelInterpretation='discrete';print(d.channelInterpretation);d.channelInterpretation='speakers';print(d.channelInterpretation);`,
    context: `const other=new OfflineAudioContext(1,128,8192);print(d.context===c,d.context===other,other.destination.context===other,Reflect.set(d,'context',other),d.context===c);`,
    numberOfInputs: `print(d.numberOfInputs,d.numberOfOutputs);d.channelCount=4;print(d.numberOfInputs);`,
    numberOfOutputs: `print(d.numberOfOutputs);d.channelCount=1;print(d.numberOfOutputs,d.channelCount);`
  });
  run(
    "AudioDestinationNode.maxChannelCount",
    context +
      `print(c.destination.maxChannelCount,c.destination.channelCount);c.destination.channelCount=3;print(c.destination.maxChannelCount,c.destination.channelCount);`
  );
  run(
    "OfflineAudioContext.length",
    context + `print(c.length,Reflect.set(c,'length',10),c.length);`
  );
  run(
    "OfflineAudioContext.startRendering",
    context +
      `const promise=c.startRendering();print(promise instanceof Promise,Object.getPrototypeOf(promise)===Promise.prototype,promise.constructor===Promise,Promise.resolve(promise)===promise);const b=await promise;print(b instanceof AudioBuffer,b.length,b.numberOfChannels,b.sampleRate,b.getChannelData(0).every(v=>v===0));b.copyToChannel(new Float32Array([1,2]),0,255);print(b.getChannelData(0)[255]);${reject("await c.startRendering()")}`,
    true
  );
  const paused = `const pause=c.suspend(1/8192);const frames=c.startRendering();await pause;print(c.currentTime,c.state);await c.resume();const b=await frames;print(b.length,c.currentTime,c.state);`;
  run(
    "OfflineAudioContext.suspend",
    context + paused + reject("await c.suspend(0)"),
    true
  );
  run(
    "OfflineAudioContext.resume",
    context + reject("await c.resume()") + paused,
    true
  );
  run(
    "BaseAudioContext.currentTime",
    context +
      `print(c.currentTime);await c.startRendering();print(c.currentTime,c.currentTime*c.sampleRate);const partial=new OfflineAudioContext(1,257,8192);const last=partial.suspend(129/8192),first=partial.suspend(1/8192);const done=partial.startRendering();await first;print(partial.currentTime*8192);await partial.resume();await last;print(partial.currentTime*8192);await partial.resume();print((await done).length,partial.currentTime*8192);`,
    true
  );
  run(
    "BaseAudioContext.state",
    context + `print(c.state);await c.startRendering();print(c.state);`,
    true
  );
  group("BaseAudioContext", context, {
    sampleRate: `print(c.sampleRate,c.createBuffer(1,5,16000).sampleRate,c.sampleRate);`,
    destination: `print(c.destination===c.destination,c.destination.context===c,c.destination.channelCount);`,
    createBuffer: `const b=c.createBuffer(3,7,16000);print(b instanceof AudioBuffer,b.length,b.numberOfChannels,b.sampleRate);print(c.createBuffer(1.5,2.5,8000.3).sampleRate);${reject("c.createBuffer(0,4,16000)")}${reject("c.createBuffer(1,4,Infinity)")}`
  });
  for (const [type, event] of [
    ["OfflineAudioContext", "complete"],
    ["BaseAudioContext", "statechange"]
  ]) {
    const setup =
      context +
      `let hits=0;const listener=(e:Event)=>{if(e.type==='${event}'&&e.target===c)hits++};`;
    const add = `c.addEventListener('${event}',listener);`;
    const fire = `c.dispatchEvent(new Event('${event}'));print(hits);`;
    run(type + ".addEventListener", setup + add + add + fire + fire);
    run(
      type + ".removeEventListener",
      setup + add + fire + `c.removeEventListener('${event}',listener);` + fire
    );
  }
  const complete = `let result:AudioBuffer|undefined; c.oncomplete=e=>{result=e.renderedBuffer};const b=await c.startRendering();print(b===result,b.length);`;
  run("OfflineAudioContext.oncomplete", context + complete, true);
  run(
    "OfflineAudioContextEventMap.complete",
    context +
      `c.addEventListener('complete',e=>print(e instanceof OfflineAudioCompletionEvent,e.type,e.renderedBuffer.length,e.target===c));await c.startRendering();`,
    true
  );
  run(
    "BaseAudioContext.onstatechange",
    context +
      `let count=0;c.onstatechange=()=>count++;c.dispatchEvent(new Event('statechange'));c.onstatechange=null;c.dispatchEvent(new Event('statechange'));print(count);`
  );
  run(
    "BaseAudioContextEventMap.statechange",
    context +
      `const changed=new Promise<Event>(resolve=>c.addEventListener('statechange',resolve,{once:true}));const rendered=c.startRendering();const e=await changed;print(e.type,e.target===c,e.bubbles);await rendered;`,
    true
  );
}
