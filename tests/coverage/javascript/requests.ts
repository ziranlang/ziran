import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function requests(p: Probes) {
  const { run } = browserProbes(p);
  run(
    "fetch",
    `const answer=await fetch('data:text/plain,one%00two');print(answer.status,answer.ok,Array.from(new Uint8Array(await answer.arrayBuffer())).join(','));const controller=new AbortController();controller.abort('stop');try{await fetch('data:text/plain,unused',{signal:controller.signal});}catch(e){print(e==='stop');}`,
    true
  );
  const url = `const url='https://ZIRAN-LANG.org:443/old/../docs?a=1#section';`;
  const base = url + `const req=new Request(url);`;
  run(
    "Request",
    base +
      `print(req.url,req.method,req.bodyUsed,req instanceof Request);const local=await fetch(new Request('data:text/plain,hello%20world'));print(local.status,await local.text());try{new Request('https://u:p@ziran-lang.org/');}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "Request.prototype",
    base +
      `print(Object.getPrototypeOf(req)===Request.prototype,req.clone() instanceof Request);`
  );
  run(
    "Request.url",
    base +
      `print(req.url,new Request(req).url,new Request(new URL('https://waozi.xyz:443')).url);`
  );
  run(
    "Request.destination",
    base +
      `print(req.destination==='',new Request(req,{method:'POST',body:'a'}).destination==='');`
  );
  const settings: Record<string, [string, string]> = {
    cache: ["no-store", "force-cache"],
    credentials: ["include", "omit"],
    integrity: ["sha256-abc", "sha384-def"],
    keepalive: ["true", "false"],
    method: ["post", "patch"],
    mode: ["same-origin", "no-cors"],
    redirect: ["manual", "error"],
    referrer: ["", "about:client"],
    referrerPolicy: ["no-referrer", "origin"]
  };
  for (const [key, [first, second]] of Object.entries(settings)) {
    const literal = (value: string) =>
      key === "keepalive" ? value : JSON.stringify(value);
    const set = `const a=new Request(req,{${key}:${literal(first)}});`;
    run("Request." + key, base + set + `print(req.${key},a.${key},a.clone().${key});`);
    const errors: Record<string, string> = {
      cache: `try{new Request(url,{cache:'only-if-cached'});}catch(e){print((e as Error).name);}`,
      method: `for(const method of ['TRACE','bad method','CONNECT']){try{new Request(url,{method});}catch(e){print((e as Error).name);}}`,
      mode: `try{new Request(url,{mode:'no-cors',method:'PUT'});}catch(e){print((e as Error).name);}`,
      referrer: `try{new Request(url,{referrer:'https://['});}catch(e){print((e as Error).name);}`
    };
    run(
      "RequestInit." + key,
      base +
        set +
        `const b=new Request(a,{${key}:${literal(second)}});print(a.${key},b.${key});` +
        (errors[key] ?? "")
    );
  }
  run(
    "Request.headers",
    url +
      `const req=new Request(url,{method:'POST',body:'body',headers:{'X-Tag':'one'}});const other=req.clone();req.headers.append('x-tag','two');print(req.headers===req.headers,req.headers.get('x-tag'),other.headers.get('x-tag'),req.headers.get('Content-Type'));
    {const a=new Request(url,{headers:{'Cookie':'x=y','Host':'ignored','X-Tag':'one'}});a.headers.append('Content-Length','100');print(a.headers.has('cookie'),a.headers.has('host'),a.headers.has('Content-Length'),a.headers.get('X-Tag'));const b=new Request(url,{mode:'no-cors',headers:{'X-tag':'two','Accept':'text/plain'}});b.headers.set('Content-Type','application/json');print(b.headers.has('x-tag'),b.headers.get('Accept'),b.headers.has('content-type'));}`
  );
  run(
    "RequestInit.headers",
    url +
      `const h=new Headers([['X-Tag',' value ']]);const a=new Request(url,{headers:h});h.delete('X-Tag');const b=new Request(a,{headers:[['other','two']]});print(a.headers.get('X-Tag'),b.headers.has('X-Tag'),b.headers.get('other'));`
  );
  run(
    "Request.signal",
    base +
      `const a=req.clone();print(req.signal===req.signal,a.signal!==req.signal,a.signal.aborted,req.signal instanceof AbortSignal);`
  );
  run(
    "RequestInit.signal",
    url +
      `const c=new AbortController();const a=new Request('data:text/plain,offline',{signal:c.signal});const b=a.clone();const d=new Request(a,{signal:null});c.abort('done');print(a.signal!==c.signal,a.signal.reason,b.signal.reason,d.signal.aborted);try{await fetch(b);}catch(e){print(e==='done');}`,
    true
  );
  run(
    "Request.clone",
    url +
      `const a=new Request(url,{method:'POST',body:'λ'});const b=a.clone();print(a.bodyUsed,b.bodyUsed,await b.text(),a.bodyUsed,b.bodyUsed,await a.text());try{a.clone();}catch(e){print((e as Error).name);}`,
    true
  );
  run(
    "RequestInit.body",
    url +
      `const data=new Uint8Array([65,0,66]);const a=new Request(url,{method:'post',body:data});data[0]=42;const b=new Request(a);print(a.bodyUsed,b.bodyUsed,Array.from(new Uint8Array(await b.arrayBuffer())).join(','),b.bodyUsed);try{new Request(url,{body:'data'});}catch(e){print((e as Error).name);}
    {const params=new URLSearchParams();params.append('a','c d');const q=new Request(url,{method:'POST',body:params});print(q.headers.get('Content-Type'),await q.text());const r=new Request('data:text/plain,ok',{method:'POST',body:'test'});const answer=await fetch(r);print(r.bodyUsed,await answer.text());try{await fetch(r);}catch(e){print((e as Error).name)}}`,
    true
  );
  run(
    "RequestInit.priority",
    url +
      `print(new Request(url,{priority:'low'}).method);try{new Request(url,{priority:'invalid' as RequestPriority});}catch(e){print((e as Error).name);}`
  );
}
