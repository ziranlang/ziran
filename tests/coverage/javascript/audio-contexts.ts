import type { browserProbes } from "./browser.ts";

const reject = (expression: string) =>
  `try{${expression};print('accepted');}catch(e){print((e as Error).name);}`;
const context = `const c=new window.AudioContext({sampleRate:48000});`;
const element = `const audio=document.createElement('audio');`;
const destination = `const d=c.createMediaStreamDestination();const stream=d.stream;`;
// Use only a local stream, with no capture device or connection to the speakers.
export function audioContexts({ run }: ReturnType<typeof browserProbes>) {
  const check = (name: string, body: string, init = context) =>
    run(
      name,
      init + `try{${body}}finally{if(c.state!=='closed')await c.close();}`,
      true
    );
  const streamed = (name: string, body: string) =>
    check(
      name,
      destination +
        `try{${body}}finally{for(const track of stream.getTracks())track.stop();}`
    );
  check(
    "AudioContext",
    `print(c instanceof window.BaseAudioContext,c.destination.context===c,c.sampleRate);` +
      reject("new window.AudioContext({sampleRate:1})")
  );
  check(
    "AudioContext.prototype",
    `print(Object.getPrototypeOf(c)===window.AudioContext.prototype,Object.getPrototypeOf(window.AudioContext.prototype)===window.BaseAudioContext.prototype);`
  );
  for (const key of ["baseLatency", "outputLatency"]) {
    check(
      "AudioContext." + key,
      `const n=c.${key};print(Number.isFinite(n),n>=0,Reflect.set(c,'${key}',-1));`
    );
  }
  check(
    "AudioContext.close",
    `await c.close();print(c.state);` + reject("await c.close()")
  );
  check(
    "AudioContext.suspend",
    `await c.suspend();print(c.state);await c.suspend();print(c.state);await c.close();` +
      reject("await c.suspend()")
  );
  check(
    "AudioContext.resume",
    `await c.close();print(c.state);` + reject("await c.resume()")
  );
  check(
    "AudioContext.getOutputTimestamp",
    `const a=c.getOutputTimestamp();const b=c.getOutputTimestamp();print(a!==b,Object.keys(a).sort().join());`
  );
  for (const key of ["contextTime", "performanceTime"]) {
    check(
      "AudioTimestamp." + key,
      `const stamp:AudioTimestamp=c.getOutputTimestamp();print(Object.hasOwn(stamp,'${key}'),Number.isFinite(stamp.${key}),stamp.${key}!>=0);`
    );
  }
  for (const action of ["add", "remove"]) {
    check(
      "AudioContext." + action + "EventListener",
      `let n=0;const hit=()=>n++;c.addEventListener('statechange',hit);c.${action}EventListener('statechange',hit);c.dispatchEvent(new window.Event('statechange'));print(n);c.removeEventListener('statechange',hit);`
    );
  }
  check(
    "AudioContextOptions.sampleRate",
    `print(c.sampleRate);options.sampleRate=32000;print(c.sampleRate);` +
      reject(`new window.AudioContext({sampleRate:0})`),
    `const options:AudioContextOptions={sampleRate:44100};const c=new window.AudioContext(options);`
  );
  check(
    "AudioContextOptions.latencyHint",
    `print(reads,Number.isFinite(c.baseLatency));` +
      reject(`Reflect.construct(window.AudioContext,[{latencyHint:'bogus'}])`),
    `let reads=0;const options:AudioContextOptions={get latencyHint(){reads++;return 'interactive' as const;}};const c=new window.AudioContext(options);`
  );
  check(
    "AudioContext.createMediaElementSource",
    element +
      `const a=c.createMediaElementSource(audio);print(a.mediaElement===audio,a.context===c);` +
      reject("c.createMediaElementSource(audio)")
  );
  const elementNode =
    element + `const a=new window.MediaElementAudioSourceNode(c,{mediaElement:audio});`;
  check(
    "MediaElementAudioSourceNode",
    elementNode +
      `print(a instanceof window.AudioNode,a.numberOfInputs,a.numberOfOutputs);`
  );
  check(
    "MediaElementAudioSourceNode.prototype",
    elementNode +
      `print(Object.getPrototypeOf(a)===window.MediaElementAudioSourceNode.prototype,Object.getPrototypeOf(window.MediaElementAudioSourceNode.prototype)===window.AudioNode.prototype);`
  );
  check(
    "MediaElementAudioSourceNode.mediaElement",
    elementNode +
      `print(a.mediaElement===audio,Reflect.set(a,'mediaElement',null),a.mediaElement===audio);`
  );
  check(
    "MediaElementAudioSourceOptions.mediaElement",
    element +
      `const options:MediaElementAudioSourceOptions={mediaElement:audio};const a=new window.MediaElementAudioSourceNode(c,options);options.mediaElement=document.createElement('video');print(a.mediaElement===audio,a.mediaElement===options.mediaElement);`
  );
  streamed(
    "AudioContext.createMediaStreamDestination",
    `print(d instanceof window.MediaStreamAudioDestinationNode,d.context===c,stream.getAudioTracks().length);`
  );
  streamed(
    "AudioContext.createMediaStreamSource",
    `const a=c.createMediaStreamSource(stream);print(a instanceof window.MediaStreamAudioSourceNode,a.context===c);` +
      reject("c.createMediaStreamSource(new window.MediaStream())")
  );
  check(
    "MediaStreamAudioDestinationNode",
    `const d=new window.MediaStreamAudioDestinationNode(c);try{print(d instanceof window.AudioNode,d.numberOfInputs,d.numberOfOutputs);}finally{for(const track of d.stream.getTracks())track.stop();}`
  );
  streamed(
    "MediaStreamAudioDestinationNode.prototype",
    `print(Object.getPrototypeOf(d)===window.MediaStreamAudioDestinationNode.prototype,Object.getPrototypeOf(window.MediaStreamAudioDestinationNode.prototype)===window.AudioNode.prototype);`
  );
  streamed(
    "MediaStreamAudioDestinationNode.stream",
    `print(stream===d.stream,stream.active,stream.getTracks()[0].kind,Reflect.set(d,'stream',null));`
  );
  const node = `const a=new window.MediaStreamAudioSourceNode(c,{mediaStream:stream});`;
  streamed(
    "MediaStreamAudioSourceNode",
    node + `print(a instanceof window.AudioNode,a.numberOfInputs,a.numberOfOutputs);`
  );
  streamed(
    "MediaStreamAudioSourceNode.prototype",
    node +
      `print(Object.getPrototypeOf(a)===window.MediaStreamAudioSourceNode.prototype,Object.getPrototypeOf(window.MediaStreamAudioSourceNode.prototype)===window.AudioNode.prototype);`
  );
  streamed(
    "MediaStreamAudioSourceNode.mediaStream",
    node +
      `print(a.mediaStream===stream,Reflect.set(a,'mediaStream',null),a.mediaStream===stream);`
  );
  streamed(
    "MediaStreamAudioSourceOptions.mediaStream",
    `const options:MediaStreamAudioSourceOptions={mediaStream:stream};const a=new window.MediaStreamAudioSourceNode(c,options);options.mediaStream=new window.MediaStream();print(a.mediaStream===stream);` +
      reject("new window.MediaStreamAudioSourceNode(c,options)")
  );
}
