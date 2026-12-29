import type { browserProbes } from "./browser.ts";

const audio = `const context=new window.AudioContext({sampleRate:48000});const dest=context.createMediaStreamDestination();const t=dest.stream.getAudioTracks()[0];`;
const video = `const canvas=document.createElement('canvas');canvas.width=64;canvas.height=32;const t=canvas.captureStream(12).getVideoTracks()[0];`;
const finish = `}finally{t.stop();`;

export function trackConstraints({ run }: ReturnType<typeof browserProbes>) {
  const probe = (name: string, body: string, sound = false) =>
    run(
      name,
      (sound ? audio : video) +
        `try{` +
        body +
        finish +
        (sound ? "await context.close();" : "") +
        "}",
      true
    );
  for (const [kind, key, value, sound] of [
    ["Boolean", "autoGainControl", "false", true],
    ["BooleanOrDOMString", "echoCancellation", "false", true],
    ["DOMString", "facingMode", "'user'", false],
    ["Double", "frameRate", "12", false],
    ["ULong", "width", "64", false]
  ] as const) {
    const type =
      "Constrain" +
      kind +
      (["Double", "ULong"].includes(kind) ? "Range" : "Parameters");
    for (const prop of ["ideal", "exact"]) {
      probe(
        type + "." + prop,
        `let reads=0;const option:${type}={get ${prop}(){reads++;return ${value} as const;}};const constraints:MediaTrackConstraints={${key}:option};try{await t.applyConstraints(constraints);print(reads,JSON.stringify(t.getConstraints().${key}));}catch(e){print(reads,(e as Error).name,JSON.stringify((e as OverconstrainedError).constraint));}`,
        sound
      );
    }
  }
  for (const [kind, key, value] of [
    ["DoubleRange", "frameRate", 12],
    ["ULongRange", "width", 64]
  ]) {
    for (const prop of ["min", "max"]) {
      probe(
        kind + "." + prop,
        `let reads=0;const range:${kind}={get ${prop}(){reads++;return ${value};}};await t.applyConstraints({${key}:range});print(reads,JSON.stringify(t.getConstraints().${key}));`
      );
    }
  }
  for (const [key, value] of [
    ["autoGainControl", "false"],
    ["channelCount", "2"],
    ["deviceId", "'desired'"],
    ["echoCancellation", "false"],
    ["groupId", "'group'"],
    ["noiseSuppression", "false"],
    ["sampleRate", "48000"],
    ["sampleSize", "16"],
    ["displaySurface", "'monitor'"],
    ["facingMode", "'user'"]
  ]) {
    probe(
      "MediaTrackConstraintSet." + key,
      `let reads=0;const o:MediaTrackConstraintSet={get ${key}(){reads++;return ${value} as const;}};try{await t.applyConstraints(o);print(reads,JSON.stringify(t.getConstraints().${key}));}catch(e){print(reads,(e as Error).name,JSON.stringify((e as OverconstrainedError).constraint));}`,
      !["displaySurface", "facingMode"].includes(key)
    );
  }
  // AudioContext tracks expose only a subset of the optional dictionary members.
  for (const key of ["channelCount", "deviceId", "sampleRate", "sampleSize"]) {
    probe(
      "MediaTrackSettings." + key,
      `const o:MediaTrackSettings=t.getSettings();print(Object.hasOwn(o,'${key}'),${key.endsWith("Id") ? `typeof o.${key},!!o.${key}` : `o.${key}`});`,
      true
    );
  }
  for (const key of [
    "autoGainControl",
    "deviceId",
    "echoCancellation",
    "noiseSuppression",
    "sampleSize"
  ]) {
    probe(
      "MediaTrackCapabilities." + key,
      `const o:MediaTrackCapabilities=t.getCapabilities();print(Object.hasOwn(o,'${key}'),${key.endsWith("Id") ? `typeof o.${key},!!o.${key}` : `JSON.stringify(o.${key})`});`,
      true
    );
  }
  const bad = `const err=await t.applyConstraints({width:{min:90,max:10}}).then(()=>{throw Error('expected an invalid range');},(e:OverconstrainedError)=>e);`;
  probe(
    "OverconstrainedError",
    bad +
      `print(err instanceof window.OverconstrainedError,err instanceof window.DOMException,err.name);`
  );
  probe(
    "OverconstrainedError.prototype",
    bad +
      `print(Object.getPrototypeOf(err)===window.OverconstrainedError.prototype,Object.getPrototypeOf(window.OverconstrainedError.prototype)===window.DOMException.prototype);`
  );
  probe(
    "OverconstrainedError.constraint",
    bad + `print(err.constraint,Reflect.set(err,'constraint','other'),err.constraint);`
  );
}
