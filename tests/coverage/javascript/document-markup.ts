import type { browserProbes } from "./browser.ts";

const highlights = `const text=document.createTextNode('alpha beta');document.body.appendChild(text);const a=document.createRange();a.setStart(text,0);a.setEnd(text,5);const b=document.createRange();b.setStart(text,6);b.setEnd(text,10);const h=new window.Highlight(a,b);`;
const registry = highlights + `const registry=window.CSS.highlights;`;
const target = `const el=document.createElement('div');`;
const apply = (markup: string) =>
  `Reflect.apply(el.setHTMLUnsafe,el,['${markup}',{sanitizer:s}]);print(el.innerHTML);`;

export function documentMarkup({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "Highlight",
    highlights + `print(h.size,h.has(a),h.has(b));h.delete(a);print(h.size,h.has(a));`
  );
  group("Highlight", highlights, {
    prototype: `print(Object.getPrototypeOf(h)===window.Highlight.prototype,Object.prototype.toString.call(h));`,
    priority: `print(h.priority);h.priority=-3;print(h.priority);h.priority=7;print(h.priority);`,
    type: `print(h.type);h.type='spelling-error';print(h.type);h.type='grammar-error';print(h.type);`,
    forEach: `const seen:string[]=[];h.forEach((value,key,set)=>{if(key===value&&set===h)seen.push(value.toString());});print(seen.join());`
  });
  run(
    "CSS.highlights",
    registry +
      `registry.set('match',h);try{print(window.CSS.highlights===registry,window.CSS.highlights.get('match')===h);}finally{registry.delete('match');}`
  );
  run(
    "HighlightRegistry",
    registry +
      `print(registry instanceof window.HighlightRegistry);registry.set('first',h);registry.set('first',new window.Highlight(b));print(registry.size,registry.get('first')!.size);registry.clear();print(registry.size);`
  );
  group("HighlightRegistry", registry, {
    prototype: `print(Object.getPrototypeOf(registry)===window.HighlightRegistry.prototype,Object.prototype.toString.call(registry));`,
    forEach: `registry.set('one',h);registry.set('two',new window.Highlight(a));const seen:string[]=[];registry.forEach((value,key,map)=>{if(map===registry)seen.push(key+value.size);});registry.clear();print(seen.join());`
  });
  const elements = "<b>one</b><i>two</i>";
  const attributes = '<b title="one" lang="en" data-flag="yes">text</b>';
  const mutate = (name: string, options: string, change: string, markup: string) =>
    run(
      "Sanitizer." + name,
      target +
        `const s=new window.Sanitizer(${options});` +
        apply(markup) +
        `s.${name}(${change});` +
        apply(markup)
    );
  run(
    "Sanitizer.prototype",
    `const s=new window.Sanitizer();print(Object.getPrototypeOf(s)===window.Sanitizer.prototype,Object.prototype.toString.call(s));`
  );
  mutate("allowElement", `{elements:['b']}`, `'i'`, elements);
  mutate("removeElement", `{}`, `'i'`, elements);
  mutate("allowAttribute", `{attributes:['title']}`, `'lang'`, attributes);
  mutate("removeAttribute", `{}`, `'lang'`, attributes);
  mutate("replaceElementWithChildren", `{}`, `'i'`, elements);
  mutate("setComments", `{comments:false}`, `true`, "before<!--note-->after");
  mutate(
    "setDataAttributes",
    `{attributes:['title'],dataAttributes:false}`,
    `true`,
    attributes
  );
  mutate("removeUnsafe", `{}`, "", '<b>ok</b><script type="text/plain">inert</script>');
  run(
    "SanitizerConfig.dataAttributes",
    target +
      `for(const dataAttributes of [true,false]){const cfg:SanitizerConfig={attributes:['title'],dataAttributes};const s=new window.Sanitizer(cfg);${apply(attributes)}}`
  );
  run(
    "SanitizerConfig.replaceWithChildrenElements",
    target +
      `const cfg:SanitizerConfig={replaceWithChildrenElements:['i']};const s=new window.Sanitizer(cfg);${apply(elements)}`
  );
  for (const key of ["attributes", "removeAttributes"]) {
    run(
      "SanitizerElementNamespaceWithAttributes." + key,
      target +
        `const entry:SanitizerElementNamespaceWithAttributes={name:'b',${key}:['title']};const s=new window.Sanitizer({elements:[entry]});${apply(attributes)}`
    );
  }
}
