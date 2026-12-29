import type { Probes } from "../typescript/probes.ts";
import { browserProbes } from "./browser.ts";

export function fonts(p: Probes) {
  const { run, group } = browserProbes(p);
  const face = `const f=new window.FontFace('ProbeFace','local(ProbeUnloaded)');`;
  run(
    "FontFace",
    face +
      `print(f instanceof window.FontFace,f.family,f.status);const bad=new window.FontFace('Bad','invalid');print(bad.status);`
  );
  group("FontFace", face, {
    prototype: `print(Object.getPrototypeOf(f)===window.FontFace.prototype,window.FontFace.prototype.constructor===window.FontFace);`,
    family: `print(f.family);f.family='Renamed';print(f.family);`,
    status: `print(f.status);const invalid=new window.FontFace('Broken','invalid');print(invalid.status);`
  });
  for (const [key, value] of Object.entries({
    ascentOverride: "85%",
    descentOverride: "15%",
    lineGapOverride: "0%",
    display: "swap",
    featureSettings: '"liga" 0',
    stretch: "expanded",
    style: "italic",
    unicodeRange: "U+0041-005A",
    variationSettings: '"wght" 450',
    weight: "650"
  })) {
    run(
      "FontFace." + key,
      face +
        `print(f.${key});f.${key}='${value}';print(f.${key});try{Reflect.set(f,'${key}','!');}catch(err){print((err as Error).name);}print(f.${key});`
    );
    run(
      "FontFaceDescriptors." + key,
      `const opts:FontFaceDescriptors={${key}:'${value}'};const f=new window.FontFace('ProbeFace','local(ProbeUnloaded)',opts);print(f.${key},f.status);`
    );
  }
  // Invalid in-memory bytes exercise actual decoding without installed fonts or network I/O.
  const broken = `const f=new window.FontFace('Broken',new Uint8Array([1,2,3,4]));`;
  for (const key of ["load", "loaded"]) {
    run(
      "FontFace." + key,
      broken +
        `const promise=f.${key === "load" ? "load()" : "loaded"};print(promise===f.loaded);try{await promise;}catch(err){print((err as Error).name,f.status);}`,
      true
    );
  }
  const set = `const s=document.fonts;`;
  const withFace = face + set;
  run(
    "FontFaceSource.fonts",
    withFace +
      `print(s===document.fonts);s.add(f);print(document.fonts.has(f));s.delete(f);print(document.fonts.has(f));`
  );
  run(
    "FontFaceSet",
    set +
      `print(s instanceof window.FontFaceSet,s instanceof window.EventTarget,s===document.fonts);`
  );
  group("FontFaceSet", set, {
    prototype: `print(Object.getPrototypeOf(s)===window.FontFaceSet.prototype,window.FontFaceSet.prototype.constructor===window.FontFaceSet);`,
    addEventListener: `let n=0;s.addEventListener('loading',()=>{n++;},{once:true});s.dispatchEvent(new window.Event('loading'));s.dispatchEvent(new window.Event('loading'));print(n);`,
    removeEventListener: `let n=0;const count=()=>{n++;};s.addEventListener('loading',count);s.dispatchEvent(new window.Event('loading'));print(n);s.removeEventListener('loading',count);s.dispatchEvent(new window.Event('loading'));print(n);`
  });
  group("FontFaceSet", withFace, {
    check: `s.add(f);print(s.check('12px ProbeFace'));s.delete(f);print(s.check('12px ProbeFace'));`,
    forEach: `s.add(f);s.forEach((value,key,owner)=>{if(value===f)print(value.family,key===value,owner===s);});`,
    status: `s.add(f);print(s.status,f.status,Reflect.set(s,'status','loading'));`
  });
  run("FontFaceSet.ready", set + `print(await s.ready===s,s.status);`, true);
  run(
    "FontFaceSet.load",
    set +
      `try{await s.load('12not-a-font');}catch(err){print((err as Error).name);}print((await s.load('12px ProbeAbsent')).length);`,
    true
  );
  const event =
    face + `const ev=new window.FontFaceSetLoadEvent('loadingdone',{fontfaces:[f]});`;
  run(
    "FontFaceSetLoadEvent",
    event + `print(ev instanceof window.Event,ev.type,ev.bubbles,ev.fontfaces.length);`
  );
  group("FontFaceSetLoadEvent", event, {
    prototype: `print(Object.getPrototypeOf(ev)===window.FontFaceSetLoadEvent.prototype,window.FontFaceSetLoadEvent.prototype.constructor===window.FontFaceSetLoadEvent);`,
    fontfaces: `print(ev.fontfaces[0]===f,Object.isFrozen(ev.fontfaces),ev.fontfaces===ev.fontfaces);`
  });
  run(
    "FontFaceSetLoadEventInit.fontfaces",
    face +
      `const faces=[f];const ev=new window.FontFaceSetLoadEvent('loadingerror',{fontfaces:faces});faces.pop();print(ev.fontfaces.length,ev.fontfaces[0]===f);`
  );
  for (const type of ["loading", "loadingdone", "loadingerror"]) {
    const dispatch = `s.dispatchEvent(new window.FontFaceSetLoadEvent('${type}'));`;
    run(
      "FontFaceSet.on" + type,
      set +
        `s.on${type}=ev=>print(ev.type,ev.target===s);${dispatch}s.on${type}=null;${dispatch}`
    );
    run(
      "FontFaceSetEventMap." + type,
      set +
        `s.addEventListener('${type}',(ev:FontFaceSetEventMap['${type}'])=>print(ev.type,ev.target===s,ev instanceof window.FontFaceSetLoadEvent));` +
        dispatch
    );
  }
}
