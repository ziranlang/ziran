import type { browserProbes } from "./browser.ts";

const plugin = `const list=window.navigator.plugins;const p=list.item(0)!;`;
const mime = plugin + `const m=p.item(0)!;`;
const reject = (expr: string) =>
  `try{${expr};print('accepted');}catch(e){print((e as Error).name);}`;

export function browserPlugins({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "Plugin",
    plugin +
      `print(p instanceof window.Plugin,Object.prototype.toString.call(p));` +
      reject("Reflect.construct(window.Plugin,[])")
  );
  group("Plugin", plugin, {
    prototype: `print(Object.getPrototypeOf(p)===window.Plugin.prototype,p.constructor===window.Plugin);`,
    item: `print(p.item(0)===p[0],p.item(p.length)===null,p.item(-1)===null);print(p[0]===p[0],p[0].type===p.item(0)!.type,p[0]===window.navigator.mimeTypes[0]);`,
    namedItem: `print(p.namedItem(p[0].type)===p[0],p.namedItem('missing/type')===null);const key=p[0].type;print(Reflect.get(p,key)===Reflect.get(p,key),p.namedItem(key)!.type===key);`,
    length: `print(p.length,Array.from(p).length,Reflect.set(p,'length',0));`,
    name: `print(p.name.length>0,list.namedItem(p.name)===p,Reflect.set(p,'name','other'));`,
    filename: `print(p.filename.length>0,Reflect.set(p,'filename','changed'),p.filename);`,
    description: `print(p.description.length>0,Reflect.set(p,'description','changed'),p.description);`,
    "[Symbol.iterator]": `const it=p[Symbol.iterator]();print(it.next().value===p.item(0),Array.from(p).map(m=>m.type).join());`
  });
  run(
    "MimeType",
    mime +
      `print(m instanceof window.MimeType,Object.prototype.toString.call(m));` +
      reject("Reflect.construct(window.MimeType,[])")
  );
  group("MimeType", mime, {
    prototype: `print(Object.getPrototypeOf(m)===window.MimeType.prototype,m.constructor===window.MimeType);`,
    enabledPlugin: `print(m.enabledPlugin===p,m.enabledPlugin.namedItem(m.type)===m,Reflect.set(m,'enabledPlugin',null));const other=list.item(1)!;print(other[0].enabledPlugin===other,other.namedItem(m.type)!.enabledPlugin===other,other[0]===m);`,
    type: `print(m.type,p.namedItem(m.type)===m,Reflect.set(m,'type','other'));`,
    suffixes: `print(m.suffixes,Reflect.set(m,'suffixes','other'),m.suffixes);`,
    description: `print(m.description,Reflect.set(m,'description','other'),m.description);`
  });
  const ext = `const x=window.external;`;
  run(
    "Window.external",
    ext +
      `print(x instanceof window.External,x===window.external,Reflect.set(window,'external',null));`
  );
  run(
    "External",
    ext +
      `print(Object.prototype.toString.call(x));` +
      reject("Reflect.construct(window.External,[])")
  );
  group("External", ext, {
    prototype: `print(Object.getPrototypeOf(x)===window.External.prototype,x.constructor===window.External);`,
    AddSearchProvider:
      `print(x.AddSearchProvider());` +
      reject("Reflect.apply(x.AddSearchProvider,{},[])"),
    IsSearchProviderInstalled:
      `print(x.IsSearchProviderInstalled());` +
      reject("Reflect.apply(x.IsSearchProviderInstalled,{},[])")
  });
}
