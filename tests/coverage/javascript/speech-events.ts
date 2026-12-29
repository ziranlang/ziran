import type { browserProbes } from "./browser.ts";

type Browser = ReturnType<typeof browserProbes>;
const synth = `const s=window.speechSynthesis;`;
const utterance = `const u=new window.SpeechSynthesisUtterance('one two');`;
const event =
  utterance +
  `const e=new window.SpeechSynthesisEvent('boundary',{utterance:u,charIndex:4,charLength:3,elapsedTime:0.25,name:'word'});`;

export function speechEvents({ run, group }: Browser) {
  run(
    "speechSynthesis",
    `print(speechSynthesis===window.speechSynthesis,speechSynthesis instanceof window.SpeechSynthesis);`
  );
  run(
    "Window.speechSynthesis",
    synth +
      `print(s===window.speechSynthesis,Reflect.set(window,'speechSynthesis',null),s===window.speechSynthesis);`
  );
  run(
    "SpeechSynthesis",
    synth +
      `print(s instanceof window.EventTarget,Object.prototype.toString.call(s));try{Reflect.construct(window.SpeechSynthesis,[]);}catch(e){print((e as Error).name);}`
  );
  // No live speech. Use only an empty utterance, and cancel in the same task.
  group("SpeechSynthesis", synth, {
    prototype: `print(Object.getPrototypeOf(s)===window.SpeechSynthesis.prototype,window.SpeechSynthesis.prototype.constructor===window.SpeechSynthesis);`,
    getVoices: `const voices=s.getVoices();print(Array.isArray(voices),voices!==s.getVoices(),voices.every(v=>typeof v.lang==='string'));`,
    pause: `s.pause();print(s.paused,s.speaking);s.resume();`,
    paused: `print(s.paused,Reflect.set(s,'paused',true));s.pause();print(s.paused);s.resume();print(s.paused);`,
    resume: `s.pause();s.resume();s.resume();print(s.paused,s.pending);`,
    pending: `print(s.pending,Reflect.set(s,'pending',true));s.cancel();print(s.pending);`,
    speaking: `print(s.speaking,Reflect.set(s,'speaking',true));s.cancel();print(s.speaking);`,
    speak: `const u=new window.SpeechSynthesisUtterance('');s.speak(u);print(s.speaking,s.pending);s.cancel();try{Reflect.apply(s.speak,s,[{}]);}catch(e){print((e as Error).name);}`,
    cancel: `s.speak(new window.SpeechSynthesisUtterance(''));s.cancel();s.cancel();print(s.pending,s.speaking);`,
    onvoiceschanged: `let n=0;s.onvoiceschanged=()=>{n++;};s.dispatchEvent(new window.Event('voiceschanged'));s.onvoiceschanged=null;s.dispatchEvent(new window.Event('voiceschanged'));print(n);`
  });
  run(
    "SpeechSynthesisEventMap.voiceschanged",
    synth +
      `s.addEventListener('voiceschanged',(e:SpeechSynthesisEventMap['voiceschanged'])=>print(e.type,e.target===s,e.bubbles));s.dispatchEvent(new window.Event('voiceschanged'));`
  );
  run(
    "SpeechSynthesisUtterance",
    utterance +
      `print(u instanceof window.EventTarget,u.text,new window.SpeechSynthesisUtterance().text.length);`
  );
  group("SpeechSynthesisUtterance", utterance, {
    prototype: `print(Object.getPrototypeOf(u)===window.SpeechSynthesisUtterance.prototype,Object.getPrototypeOf(window.SpeechSynthesisUtterance.prototype)===window.EventTarget.prototype);`,
    text: `print(u.text);u.text='a🌳b';print(u.text,u.text.length);`,
    lang: `print(u.lang.length);u.lang='es-PY';print(u.lang);`,
    voice: `print(u.voice);u.voice=null;try{Reflect.set(u,'voice',{});}catch(e){print((e as Error).name);}print(u.voice);`
  });
  for (const key of ["volume", "pitch", "rate"]) {
    run(
      "SpeechSynthesisUtterance." + key,
      utterance +
        `print(u.${key});for(const v of [-2,0.5,20]){u.${key}=v;print(u.${key});}`
    );
  }
  run(
    "SpeechSynthesisEvent",
    event +
      `print(e instanceof window.Event,e.type,e.bubbles);try{Reflect.construct(window.SpeechSynthesisEvent,['x',{}]);}catch(err){print((err as Error).name);}`
  );
  run(
    "SpeechSynthesisEvent.prototype",
    event +
      `print(Object.getPrototypeOf(e)===window.SpeechSynthesisEvent.prototype,Object.getPrototypeOf(window.SpeechSynthesisEvent.prototype)===window.Event.prototype);`
  );
  for (const [key, value] of Object.entries({
    charIndex: 3,
    charLength: 4,
    elapsedTime: 0.5,
    name: "'mark'",
    utterance: "u"
  })) {
    const read = key === "utterance" ? "e.utterance===u" : "e." + key;
    run(
      "SpeechSynthesisEvent." + key,
      event + `print(${read},Reflect.set(e,'${key}',null),${read});`
    );
    run(
      "SpeechSynthesisEventInit." + key,
      utterance +
        `const opts:SpeechSynthesisEventInit={utterance:u};opts.${key}=${value};const e=new window.SpeechSynthesisEvent('mark',opts);opts.utterance=new window.SpeechSynthesisUtterance();print(${read},e.utterance===u);`
    );
  }
  const error =
    utterance +
    `const e=new window.SpeechSynthesisErrorEvent('error',{utterance:u,error:'canceled'});`;
  run(
    "SpeechSynthesisErrorEvent",
    error + `print(e instanceof window.SpeechSynthesisEvent,e.utterance===u,e.type);`
  );
  group("SpeechSynthesisErrorEvent", error, {
    prototype: `print(Object.getPrototypeOf(e)===window.SpeechSynthesisErrorEvent.prototype,Object.getPrototypeOf(window.SpeechSynthesisErrorEvent.prototype)===window.SpeechSynthesisEvent.prototype);`,
    error: `print(e.error,Reflect.set(e,'error','interrupted'),e.error);`
  });
  run(
    "SpeechSynthesisErrorEventInit.error",
    utterance +
      `const opts:SpeechSynthesisErrorEventInit={utterance:u,error:'interrupted'};const e=new window.SpeechSynthesisErrorEvent('error',opts);opts.error='canceled';print(e.error);try{Reflect.construct(window.SpeechSynthesisErrorEvent,['error',{utterance:u,error:'invalid'}]);}catch(err){print((err as Error).name);}`
  );
  for (const type of ["boundary", "end", "error", "mark", "pause", "resume", "start"]) {
    const ev =
      type === "error"
        ? `new window.SpeechSynthesisErrorEvent('error',{utterance:u,error:'interrupted'})`
        : `new window.SpeechSynthesisEvent('${type}',{utterance:u,charIndex:1})`;
    const fire = `u.dispatchEvent(${ev});`;
    run(
      "SpeechSynthesisUtterance.on" + type,
      utterance +
        `let n=0;u.on${type}=e=>{if(e.utterance===u)n++;};${fire}u.on${type}=null;${fire}print(n);`
    );
    run(
      "SpeechSynthesisUtteranceEventMap." + type,
      utterance +
        `u.addEventListener('${type}',(e:SpeechSynthesisUtteranceEventMap['${type}'])=>print(e.type,e.target===u,e.utterance===u,${type === "error" ? "e.error" : "e.charIndex"}));` +
        fire
    );
  }
  for (const [name, base, obj, type] of [
    ["SpeechSynthesis", synth, "s", "voiceschanged"],
    ["SpeechSynthesisUtterance", utterance, "u", "end"]
  ]) {
    const setup =
      base + `let n=0;const count=()=>{n++;};${obj}.addEventListener('${type}',count);`;
    const fire = `${obj}.dispatchEvent(new window.Event('${type}'));print(n);`;
    group(name, setup, {
      addEventListener: `${obj}.addEventListener('${type}',count);${fire}`,
      removeEventListener: `${fire}${obj}.removeEventListener('${type}',count);${fire}`
    });
  }
}
