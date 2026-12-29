import type { browserProbes } from "./browser.ts";
// Data documents have their own opaque origin. Check isolation after a real load.
export function embeddedSvg({ run }: ReturnType<typeof browserProbes>) {
  for (const [tag, key] of [
    ["object", "contentDocument"],
    ["object", "contentWindow"],
    ["object", "getSVGDocument"],
    ["embed", "getSVGDocument"]
  ]) {
    const setup = `const el=document.createElement('${tag}');el.type='image/svg+xml';const url='data:image/svg+xml,'+encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg"><circle r="5"/></svg>');try{await new Promise<void>((resolve,reject)=>{const timeout=window.setTimeout(()=>reject(Error('load timeout')),4000);el.onload=()=>{window.clearTimeout(timeout);resolve();};el.onerror=()=>reject(Error('load failed'));el.${tag === "object" ? "data" : "src"}=url;document.body.appendChild(el);});`;
    const body =
      key === "contentWindow"
        ? `const w=el.contentWindow!;print(w.parent===window,w.closed,w===el.contentWindow);try{print(w.document.title);}catch(e){print((e as Error).name);}`
        : key === "contentDocument"
          ? `print(el.contentWindow!==null,el.contentDocument===null,Reflect.set(el,'contentDocument',document));`
          : `print(el.getSVGDocument()===null);try{Reflect.apply(el.getSVGDocument,document.body,[]);}catch(e){print((e as Error).name);}`;
    run(
      (tag === "object" ? "HTMLObjectElement." : "HTMLEmbedElement.") + key,
      setup + body + `}finally{el.remove();}`,
      true
    );
  }
}
