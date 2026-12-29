import type { Probes } from "../typescript/probes.ts";

export function fetchValues(p: Probes) {
  p.run(
    "Response.error",
    `const r=Response.error();print(r.status,r.type,r.ok,r.body===null);try{r.headers.set('test','value');}catch(e){print((e as Error).name);}`
  );
  p.run(
    "Response.json",
    `const r=Response.json({items:[3,7]},{status:201});print(r.status,r.headers.get('content-type'),r.bodyUsed);const data=await r.json();print(data.items.join(','),r.bodyUsed);`,
    undefined,
    "",
    true
  );
  p.run(
    "Response.redirect",
    `const r=Response.redirect('https://git.waozi.xyz/ziran/ziran',307);print(r.status,r.headers.get('location'),r.body===null);try{Response.redirect(r.headers.get('location')!,200);}catch(e){print((e as Error).name);}`
  );
  p.run(
    "RequestInit.window",
    `let read=false;const options:RequestInit={get window(){read=true;return null;}};const r=new Request('https://git.waozi.xyz/',options);print(read,r.method);try{Reflect.construct(Request,[r.url,{window:{}}]);}catch(e){print((e as Error).name);}`
  );
  p.run(
    "Blob.stream",
    `const b=new Blob(['abc','π']);const stream=b.stream();const reader=stream.getReader();print(stream.locked);const bytes:number[]=[];while(true){const item=await reader.read();if(item.done)break;bytes.push(...item.value);}reader.releaseLock();print(stream.locked,b.size,bytes.join(','));`,
    undefined,
    "",
    true
  );
  const fn = `function Item(this:{total:number},a:number,b:number){this.total=a+b;}const C=Item as unknown as new(a:number,b:number)=>{total:number};`;
  p.run(
    "NewableFunction.apply",
    fn + `const dest={total:0};C.apply(dest,[2,5]);print(dest.total,new C(1,3).total);`
  );
  p.run(
    "NewableFunction.call",
    fn + `const dest={total:1};C.call(dest,4,6);print(dest.total,new C(3,2).total);`
  );
  p.run(
    "NewableFunction.bind",
    fn +
      `const Bound=C.bind(null,5);const value=new Bound(7);print(value.total,value instanceof C,value instanceof Bound);`
  );
}
