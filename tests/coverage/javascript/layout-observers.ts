import type { browserProbes } from "./browser.ts";
// The target extends exactly halfway past the right edge of its explicit root.
const layout = `const root=document.createElement('div');root.style.cssText='position:relative;width:100px;height:80px;overflow:hidden';const target=document.createElement('div');target.style.cssText='position:absolute;left:80px;top:10px;width:40px;height:20px';root.appendChild(target);document.body.appendChild(root);`;
const intersection =
  layout +
  `const o=new window.IntersectionObserver(()=>{},{root,rootMargin:'1px 2px',threshold:[1,0.25,0.5]});`;
const observed =
  layout +
  `const e=await new Promise<IntersectionObserverEntry>(resolve=>{const o=new window.IntersectionObserver(entries=>{o.disconnect();resolve(entries[0]);},{root});o.observe(target);});`;
const resized =
  layout +
  `target.style.cssText='width:40px;height:20px;padding:3px;border:2px solid';const e=await new Promise<ResizeObserverEntry>(resolve=>{const o=new window.ResizeObserver(entries=>{o.disconnect();resolve(entries[0]);});o.observe(target,{box:'border-box'});});`;

export function layoutObservers({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "IntersectionObserver",
    intersection +
      `print(o instanceof window.IntersectionObserver,Object.prototype.toString.call(o));try{new window.IntersectionObserver(()=>{},{threshold:1.2});}catch(e){print((e as Error).name);}`
  );
  group("IntersectionObserver", intersection, {
    prototype: `print(Object.getPrototypeOf(o)===window.IntersectionObserver.prototype,o.constructor===window.IntersectionObserver);`,
    root: `print(o.root===root,new window.IntersectionObserver(()=>{}).root===null,Reflect.set(o,'root',null));`,
    rootMargin: `print(o.rootMargin,new window.IntersectionObserver(()=>{}).rootMargin);`,
    scrollMargin: `print(o.scrollMargin,new window.IntersectionObserver(()=>{},{scrollMargin:'4px 2%'}).scrollMargin);`,
    thresholds: `print(o.thresholds.join(),Object.isFrozen(o.thresholds),new window.IntersectionObserver(()=>{}).thresholds.join());`,
    takeRecords: `o.observe(target);const records=o.takeRecords();o.disconnect();print(records.length,o.takeRecords().length,records!==o.takeRecords());`
  });
  group("IntersectionObserverInit", layout, {
    root: `const opts:IntersectionObserverInit={root};const o=new window.IntersectionObserver(()=>{},opts);opts.root=null;print(o.root===root,new window.IntersectionObserver(()=>{},opts).root===null);`,
    rootMargin: `const opts:IntersectionObserverInit={rootMargin:'5% 3px 4px'};print(new window.IntersectionObserver(()=>{},opts).rootMargin);opts.rootMargin='2em';try{new window.IntersectionObserver(()=>{},opts);}catch(e){print((e as Error).name);}`,
    scrollMargin: `const opts:IntersectionObserverInit={scrollMargin:'10%'};print(new window.IntersectionObserver(()=>{},opts).scrollMargin);opts.scrollMargin='3px';print(new window.IntersectionObserver(()=>{},opts).scrollMargin);`,
    threshold: `const opts:IntersectionObserverInit={threshold:[0.7,0.1]};const o=new window.IntersectionObserver(()=>{},opts);opts.threshold=[];print(o.thresholds.join(),new window.IntersectionObserver(()=>{},opts).thresholds.join());`
  });
  for (const kind of ["IntersectionObserver", "ResizeObserver"]) {
    const options = kind === "IntersectionObserver" ? ",{root}" : "";
    run(
      kind + ".observe",
      layout +
        `const n=await new Promise<number>(resolve=>{const o=new window.${kind}(entries=>{o.disconnect();resolve(entries.filter(e=>e.target===target).length);}${options});o.observe(target);o.observe(target);});print(n);`,
      true
    );
    for (const op of ["disconnect", "unobserve"]) {
      run(
        kind + "." + op,
        layout +
          `const other=document.createElement('div');other.style.cssText='width:5px;height:5px';root.appendChild(other);const seen=await new Promise<string[]>(resolve=>{const o=new window.${kind}(entries=>{o.disconnect();resolve(entries.map(e=>e.target===target?'target':'other'));}${options});o.observe(target);o.observe(other);${op === "unobserve" ? "o.unobserve(target);" : "o.disconnect();o.observe(other);"}});print(seen.length,seen.join());`,
        true
      );
    }
  }
  const entry = (name: string, body: string) =>
    run("IntersectionObserverEntry" + name, observed + body, true);
  entry(
    "",
    `print(e instanceof window.IntersectionObserverEntry,Object.prototype.toString.call(e));`
  );
  entry(
    ".prototype",
    `print(Object.getPrototypeOf(e)===window.IntersectionObserverEntry.prototype,e.constructor===window.IntersectionObserverEntry);`
  );
  entry(".target", `print(e.target===target,e.target.parentElement===root);`);
  entry(
    ".time",
    `print(Number.isFinite(e.time),e.time>=0,e.time<=window.performance.now());`
  );
  entry(
    ".isIntersecting",
    `print(e.isIntersecting,Reflect.set(e,'isIntersecting',false));`
  );
  entry(
    ".intersectionRatio",
    `print(e.intersectionRatio,e.intersectionRatio===e.intersectionRect.width/e.boundingClientRect.width);`
  );
  entry(
    ".intersectionRect",
    `print(e.intersectionRect.width,e.intersectionRect.height,e.intersectionRect.left-e.rootBounds!.left);`
  );
  entry(
    ".boundingClientRect",
    `print(e.boundingClientRect.width,e.boundingClientRect.height,e.boundingClientRect.top-e.rootBounds!.top);`
  );
  entry(
    ".rootBounds",
    `print(e.rootBounds!.width,e.rootBounds!.height,e.rootBounds!.left===root.getBoundingClientRect().left);`
  );
  run(
    "ResizeObserver",
    `const o=new window.ResizeObserver(()=>{});print(o instanceof window.ResizeObserver,Object.prototype.toString.call(o));try{Reflect.construct(window.ResizeObserver,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "ResizeObserver.prototype",
    `const o=new window.ResizeObserver(()=>{});print(Object.getPrototypeOf(o)===window.ResizeObserver.prototype,o.constructor===window.ResizeObserver);`
  );
  run(
    "ResizeObserverOptions.box",
    layout +
      `const o=new window.ResizeObserver(()=>{});const opts:ResizeObserverOptions={box:'content-box'};o.observe(target,opts);o.disconnect();try{Reflect.apply(o.observe,o,[target,{box:'invalid'}]);}catch(e){print((e as Error).name);}`,
    true
  );
  const size = (id: string, body: string) => run(id, resized + body, true);
  size(
    "ResizeObserverEntry",
    `print(e instanceof window.ResizeObserverEntry,Object.prototype.toString.call(e));`
  );
  size(
    "ResizeObserverEntry.prototype",
    `print(Object.getPrototypeOf(e)===window.ResizeObserverEntry.prototype,e.constructor===window.ResizeObserverEntry);`
  );
  size(
    "ResizeObserverEntry.target",
    `print(e.target===target,e.target.parentElement===root);`
  );
  size(
    "ResizeObserverEntry.contentRect",
    `print(e.contentRect.x,e.contentRect.y,e.contentRect.width,e.contentRect.height);`
  );
  for (const key of ["borderBoxSize", "contentBoxSize", "devicePixelContentBoxSize"]) {
    size(
      "ResizeObserverEntry." + key,
      `const sizes=e.${key};print(sizes.length,sizes[0].inlineSize,sizes[0].blockSize,Object.isFrozen(sizes));`
    );
  }
  size(
    "ResizeObserverSize",
    `const a=e.borderBoxSize[0];print(a instanceof window.ResizeObserverSize,Object.prototype.toString.call(a));`
  );
  size(
    "ResizeObserverSize.prototype",
    `const a=e.borderBoxSize[0];print(Object.getPrototypeOf(a)===window.ResizeObserverSize.prototype,a.constructor===window.ResizeObserverSize);`
  );
  for (const key of ["inlineSize", "blockSize"]) {
    size(
      "ResizeObserverSize." + key,
      `print(e.borderBoxSize[0].${key},e.contentBoxSize[0].${key},Reflect.set(e.contentBoxSize[0],'${key}',0));`
    );
  }
}
