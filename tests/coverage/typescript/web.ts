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
    'const u = new URL("https://me:pw@waozi.xyz:8443/a/../b?q=a+b#end");';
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
      `${["username", "password", "toString"].includes(key) ? credentials : url} print(u.${key}${key.startsWith("to") ? "()" : ""});`
    );
  }
  p.run("URL", `${url} print(new URL("/next", u).href);`);
  p.run("URL.prototype", `${url} print(Object.getPrototypeOf(u) === URL.prototype);`);
  p.run("URL.searchParams", `${url} print(u.searchParams.get("q"));`);
  p.run(
    "URL.canParse",
    'print(URL.canParse("/a"), URL.canParse("/a", "https://waozi.xyz/"));'
  );
  p.run(
    "URL.parse",
    'print(URL.parse("/a") === null, URL.parse("/a", "https://waozi.xyz/")?.pathname);'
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
}
