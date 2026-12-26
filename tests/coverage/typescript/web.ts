import type { Probes } from "./probes.ts";

export function web(p: Probes) {
  p.run(
    "TextEncoder.encode",
    'const b = new TextEncoder().encode("aé"); print(b.length, b[0], b[1], b[2]);'
  );
  p.run(
    "TextEncoder.encodeInto",
    'const b = new Uint8Array(3); const r = new TextEncoder().encodeInto("aéx", b); print(r.read, r.written, b[2]);'
  );
  p.run(
    "TextDecoder.decode",
    "print(new TextDecoder().decode(new Uint8Array([97,195,169])));"
  );
  p.run("TextEncoderCommon.encoding", "print(new TextEncoder().encoding);");
  p.run("TextDecoderCommon.encoding", 'print(new TextDecoder("utf8").encoding);');
  p.run(
    "TextDecoderCommon.fatal",
    'print(new TextDecoder().fatal, new TextDecoder("utf8",{fatal:true}).fatal);'
  );
  p.run(
    "TextDecoderCommon.ignoreBOM",
    'print(new TextDecoder().ignoreBOM, new TextDecoder("utf8",{ignoreBOM:true}).ignoreBOM);'
  );
  p.run("URL.href", 'print(new URL("../b?c=2", "https://waozi.xyz/a/b").href);');
  p.run("URLSearchParams.get", 'print(new URLSearchParams("a=1&a=2").get("a"));');
  p.run(
    "AbortController.abort",
    'const c = new AbortController(); c.abort("stop"); print(c.signal.aborted,c.signal.reason);'
  );
  p.run("Blob.size", 'const b = new Blob(["aé"]); print(b.size);');

  p.run(
    "TextEncoder",
    'const b = new TextEncoder().encode("🙂"); print(b.length, b[0], b[3]);'
  );
  p.run("TextDecoder", "print(new TextDecoder().decode(new Uint8Array([255])));");
  p.run(
    "TextEncoderEncodeIntoResult.read",
    'const b = new Uint8Array(4); print(new TextEncoder().encodeInto("🙂x", b).read);'
  );
  p.run(
    "TextEncoderEncodeIntoResult.written",
    'const b = new Uint8Array(3); print(new TextEncoder().encodeInto("🙂", b).written, b[0]);'
  );
  p.run(
    "TextDecoderOptions.fatal",
    'try { new TextDecoder("utf8",{fatal:true}).decode(new Uint8Array([255])); print(false); } catch (e) { print(e instanceof TypeError); }'
  );
  p.run(
    "TextDecoderOptions.ignoreBOM",
    'const data = new Uint8Array([239,187,191,97]); print(new TextDecoder("utf8",{ignoreBOM:true}).decode(data).length, new TextDecoder().decode(data).length);'
  );
  p.run(
    "TextDecodeOptions.stream",
    "const d = new TextDecoder(); print(d.decode(new Uint8Array([195]), {stream:true}).length, d.decode(new Uint8Array([169])));"
  );
  for (const owner of [
    "TextEncoder",
    "TextDecoder",
    "URLSearchParams",
    "Blob",
    "AbortController"
  ]) {
    p.run(
      `${owner}.prototype`,
      `print(Object.getPrototypeOf(new ${owner}()) === ${owner}.prototype);`
    );
  }
  const credentials =
    'const u = new URL("https://mE user:p@ss:x@WAOZI.xyz:8443/a/../b?q=a+b#end");';
  const url = 'const u = new URL("https://waozi.xyz:8443/a/../b?q=a+b#end");';
  for (const key of [
    "hash",
    "host",
    "hostname",
    "origin",
    "password",
    "pathname",
    "port",
    "protocol",
    "search",
    "username",
    "toJSON",
    "toString"
  ]) {
    p.run(
      `URL.${key}`,
      `${["username", "password", "toString", "origin", "host"].includes(key) ? credentials : url} print(u.${key}${key.startsWith("to") ? "()" : ""});`
    );
  }
  p.run("URL", `${url} print(new URL("/next", u).href);`);
  p.run("URL.prototype", `${url} print(Object.getPrototypeOf(u) === URL.prototype);`);
  p.run(
    "URL.searchParams",
    `${url} const params = u.searchParams; print(params.get("q"), params === u.searchParams);
    params.append("k", "x y"); print(u.search, u.hash);
    u.search = "?b=2&a=1"; params.sort(); print(params.get("b"), u.search);
    u.href = "https://waozi.xyz/?a=3"; params.set("a", "4"); print(u.href);
    params.delete("a"); print(u.href);`
  );
  p.run(
    "URL.canParse",
    'print(URL.canParse("/a"), URL.canParse("/a", "https://waozi.xyz/"), URL.canParse("https://me@"), URL.canParse("https://u:x@waozi.xyz:99999/"));'
  );
  p.run(
    "URL.parse",
    'print(URL.parse("/a") === null, URL.parse("/a", "https://waozi.xyz/")?.pathname, URL.parse("https://me@") === null, URL.parse("https://waozi.xyz:65536/") === null);'
  );
  const query = 'const q = new URLSearchParams("b=a+b&a=1&a=2");';
  for (const [method, test] of Object.entries({
    append: 'q.append("a","x y"); print(q.toString());',
    delete: 'q.delete("a"); print(q.toString());',
    set: 'q.set("a","x"); print(q.toString());',
    sort: "q.sort(); print(q.toString());",
    getAll: 'print(q.getAll("a").join(","));',
    has: 'print(q.has("a"),q.has("missing"));',
    size: "print(q.size);",
    toString: "print(q.toString());",
    forEach: "q.forEach((v,k) => print(k,v));",
    keys: 'print(Array.from(q.keys()).join(","));',
    values: 'print(Array.from(q.values()).join(","));',
    entries: 'print(Array.from(q.entries()).map(pair => pair.join(":" )).join(","));',
    "[Symbol.iterator]": "for (const [k,v] of q) print(k,v);"
  })) {
    p.run(`URLSearchParams.${method}`, query + test);
  }
  p.run(
    "URLSearchParams",
    'const q = new URLSearchParams("?name=%C3%A9"); print(q.get("name"));'
  );
  p.run("Blob", 'const b = new Blob(["é",new Uint8Array([1,2])]); print(b.size);');
  p.run("Blob.type", 'print(new Blob([],{type:"Text/Plain"}).type);');
  p.run(
    "Blob.slice",
    'const part = new Blob(["abcdef"]).slice(-3,-1,"text/plain"); print(part.size,part.type);'
  );
  p.run("Blob.text", 'print(await new Blob(["aé"]).text());', undefined, "", true);
  p.run(
    "Blob.arrayBuffer",
    'const b = new Uint8Array(await new Blob(["aé"]).arrayBuffer()); print(b.length,b[2]);',
    undefined,
    "",
    true
  );
  const controller = "const c = new AbortController(); const s = c.signal;";
  p.run("AbortController", controller + "print(s.aborted);");
  p.run("AbortController.signal", controller + "print(s === c.signal);");
  p.run(
    "AbortSignal.aborted",
    controller + "print(s.aborted); c.abort(); print(s.aborted);"
  );
  p.run(
    "AbortSignal.reason",
    controller + 'c.abort("first"); c.abort("second"); print(s.reason);'
  );
  p.run(
    "AbortSignal.throwIfAborted",
    controller +
      's.throwIfAborted(); c.abort("reason"); try {s.throwIfAborted();} catch(e) {print(e); }'
  );
  p.run(
    "AbortSignal.onabort",
    controller + 's.onabort = () => print("called"); c.abort(); c.abort();'
  );
  p.run(
    "AbortSignal.addEventListener",
    controller + 's.addEventListener("abort",()=>print("called")); c.abort();'
  );
  p.run(
    "AbortSignal.removeEventListener",
    controller +
      'let count=0; const fn=()=>count++; s.addEventListener("abort",fn); s.removeEventListener("abort",fn); c.abort(); print(count);'
  );
  events(p);
}

function events(p: Probes) {
  const eventSource =
    'const e=new Event("tick",{bubbles:true,cancelable:true,composed:true});';
  p.run("Event", eventSource + 'print(e.type,new Event("other").bubbles);');
  for (const key of [
    "type",
    "bubbles",
    "cancelable",
    "composed",
    "currentTarget",
    "target",
    "isTrusted",
    "eventPhase",
    "defaultPrevented",
    "returnValue",
    "cancelBubble",
    "srcElement"
  ]) {
    p.run("Event." + key, eventSource + `print(e.${key},new Event("other").${key});`);
  }
  for (const key of ["NONE", "AT_TARGET", "BUBBLING_PHASE", "CAPTURING_PHASE"]) {
    p.run("Event." + key, `print(Event.${key});`);
  }
  p.run("Event.timeStamp", eventSource + "print(e.timeStamp>=0);");
  p.run("Event.composedPath", eventSource + "print(e.composedPath().length);");
  p.run(
    "Event.preventDefault",
    eventSource + "e.preventDefault();print(e.defaultPrevented);"
  );
  p.run(
    "Event.stopPropagation",
    eventSource + "e.stopPropagation();print(e.cancelBubble);"
  );
  const targetSource = "const t=new EventTarget();";
  p.run(
    "Event.stopImmediatePropagation",
    targetSource +
      eventSource +
      't.addEventListener("tick",ev=>{print(ev.type);ev.stopImmediatePropagation();}); t.addEventListener("tick",()=>print("late")); t.dispatchEvent(e);'
  );
  p.run("EventTarget", targetSource + 'print(t.dispatchEvent(new Event("go")));');
  p.run(
    "EventTarget.addEventListener",
    targetSource +
      eventSource +
      't.addEventListener("tick",v=>print(v.type,v.target===t)); t.dispatchEvent(e);'
  );
  p.run(
    "EventTarget.dispatchEvent",
    targetSource +
      eventSource +
      't.addEventListener("tick",v=>v.preventDefault()); print(t.dispatchEvent(e),e.defaultPrevented);'
  );
  p.run(
    "EventTarget.removeEventListener",
    targetSource +
      eventSource +
      'const f=()=>print("called"); t.addEventListener("tick",f);t.dispatchEvent(e);t.removeEventListener("tick",f);t.dispatchEvent(e);'
  );
  const customSource = 'const c=new CustomEvent("tick",{detail:42});';
  p.run("CustomEvent", customSource + "print(c.type,c.detail);");
  p.run(
    "CustomEvent.detail",
    customSource + 'print(c.detail,new CustomEvent("x").detail);'
  );
  p.run("CustomEventInit.detail", customSource + "print(c.detail);");
  for (const [key, expression] of Object.entries({
    Event: 'new Event("x")',
    CustomEvent: 'new CustomEvent("x")',
    EventTarget: "new EventTarget()",
    FormData: "new FormData()"
  })) {
    p.run(
      `${key}.prototype`,
      `print(Object.getPrototypeOf(${expression})===${key}.prototype);`
    );
  }
  const formSource = 'const f=new FormData(); f.append("a","x"); f.append("a","y");';
  p.run("FormData", formSource + 'print(f.has("a"),f.has("b"));');
  for (const [key, src] of Object.entries({
    append: 'print(f.getAll("a").length);',
    has: 'print(f.has("a"),f.has("z"));',
    get: 'print(f.get("a"),f.get("z"));',
    getAll: 'print(f.getAll("a").join(","));',
    set: 'f.set("a","b");print(f.getAll("a").join(","));',
    delete: 'f.delete("a");print(f.has("a"));',
    forEach: "f.forEach((v,k)=>print(k,v));",
    keys: 'print(Array.from(f.keys()).join(","));',
    values: 'print(Array.from(f.values()).join(","));',
    entries: 'print(Array.from(f.entries()).map(v=>v.join(":")).join(","));',
    "[Symbol.iterator]": "for(const [k,v] of f) print(k,v);"
  })) {
    p.run("FormData." + key, formSource + src);
  }
  p.run(
    "Blob.bytes",
    'const b=await new Blob(["é"]).bytes();print(b.length,b[1]);',
    undefined,
    "",
    true
  );
  p.run("BlobPropertyBag.type", 'print(new Blob(["x"],{type:"IMAGE/PNG"}).type);');
  p.run(
    "BlobPropertyBag.endings",
    'const parts = ["a\\r\\nb\\rc\\r", "\\nd", new Uint8Array([13,10]), new Blob(["\\r\\n"])]; for (const endings of ["native","transparent"] as const) print(JSON.stringify(await new Blob(parts,{endings}).text()));',
    undefined,
    "",
    true
  );
  p.run(
    "AbortSignal.abort",
    'const s=AbortSignal.abort("stop");print(s.aborted,s.reason);'
  );
  p.run(
    "AbortSignal.any",
    'const c=new AbortController(),s=AbortSignal.any([c.signal]);print(s.aborted);c.abort("stop");print(s.aborted,s.reason);'
  );
  p.run(
    "AbortSignal",
    "const s=new AbortController().signal; print(s instanceof AbortSignal);"
  );
  p.run(
    "AbortSignal.prototype",
    "print(Object.getPrototypeOf(new AbortController().signal)===AbortSignal.prototype);"
  );
}
