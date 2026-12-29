import type { Probes } from "../typescript/probes.ts";

export function moduleValues(p: Probes) {
  p.run(
    "ImportMeta.url",
    `const meta:ImportMeta=import.meta;const url=new URL(meta.url);print(typeof meta.url,url.pathname.endsWith('run-ImportMeta.url.js'),url.search==='',url.hash==='');`
  );
  p.run(
    "ImportMeta.resolve",
    `const meta:ImportMeta=import.meta;print(meta.resolve('./sibling.js')===new URL('sibling.js',meta.url).href,meta.resolve('node:path'));`
  );
  p.run(
    "ImportCallOptions.with",
    `const url='data:application/json,%7B%22amount%22%3A19%7D';let read=false;const options:ImportCallOptions={get with(){read=true;return {type:'json'};}};const m=await import(url,options);print(read,m.default.amount);`,
    undefined,
    "",
    true
  );
  p.run(
    "Body.body",
    `const r:Body=new Response('abc');const body=r.body!;const reader=body.getReader();print(body===r.body,body.locked,r.bodyUsed);const item=await reader.read();print(new TextDecoder().decode(item.value),r.bodyUsed,(await reader.read()).done);reader.releaseLock();print(body.locked);`,
    undefined,
    "",
    true
  );
  p.run(
    "Body.formData",
    `const r:Body=new Response(new URLSearchParams('tag=one&tag=two&word=a+b'));const form=await r.formData();print(form.getAll('tag').join(','),form.get('word'),r.bodyUsed);try{await r.formData();}catch(e){print((e as Error).name);}`,
    undefined,
    "",
    true
  );
}
