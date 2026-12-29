import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Check each mutation before the microtask checkpoint so delivery timing and
// unrelated document edits cannot affect which records are observed.
export function trees(p: Probes) {
  const { run, group } = browserProbes(p);
  const tree = `const root=document.createElement("div"), a=document.createElement("a"), b=document.createElement("b"), text=document.createTextNode("one");
    a.appendChild(text);root.appendChild(a);root.appendChild(b);`;
  const observer = tree + `const o=new MutationObserver(()=>{});`;
  const children =
    observer +
    `o.observe(root,{childList:true});const x=document.createElement("i");root.insertBefore(x,b);x.remove();`;
  const records = children + `const [add,remove]=o.takeRecords();`;
  run(
    "MutationObserver",
    children + "print(o instanceof MutationObserver,o.takeRecords().length);"
  );
  group("MutationObserver", observer, {
    prototype: "print(Object.getPrototypeOf(o)===MutationObserver.prototype);",
    observe:
      'o.observe(a,{attributes:true});a.id="a";b.id="b";print(o.takeRecords().length);',
    disconnect:
      "o.observe(root,{childList:true});b.remove();o.disconnect();a.remove();print(o.takeRecords().length);",
    takeRecords:
      "o.observe(root,{childList:true});b.remove();print(o.takeRecords()[0].removedNodes[0]===b,o.takeRecords().length);"
  });
  run(
    "MutationRecord",
    records + "print(add instanceof MutationRecord, remove instanceof MutationRecord);"
  );
  group("MutationRecord", records, {
    prototype: "print(Object.getPrototypeOf(add)===MutationRecord.prototype);",
    addedNodes:
      "print(add.addedNodes.length,add.addedNodes[0]===x,remove.addedNodes.length);",
    removedNodes:
      "print(remove.removedNodes.length,remove.removedNodes[0]===x,add.removedNodes.length);",
    target: "print(add.target===root,remove.target===root);",
    nextSibling: "print(add.nextSibling===b,remove.nextSibling===b);",
    previousSibling: "print(add.previousSibling===a,remove.previousSibling===a);",
    type: 'o.observe(a,{attributes:true});a.id="a";print(add.type,o.takeRecords()[0].type);'
  });
  group(
    "MutationRecord",
    observer +
      `a.id="old";o.observe(a,{attributeOldValue:true});a.id="new";a.setAttributeNS("urn:tree","p:name","value");const [id,ns]=o.takeRecords();`,
    {
      attributeName: "print(id.attributeName,ns.attributeName);",
      attributeNamespace: "print(id.attributeNamespace,ns.attributeNamespace);",
      oldValue: "print(id.oldValue,ns.oldValue);"
    }
  );
  group("MutationObserverInit", observer, {
    attributeFilter:
      'o.observe(a,{attributeFilter:["title"]});a.id="x";a.title="y";const changes=o.takeRecords();print(changes.length,changes[0].attributeName);',
    attributes:
      'o.observe(a,{attributes:true});a.id="x";text.remove();print(o.takeRecords().length);',
    attributeOldValue:
      'a.id="old";o.observe(a,{attributeOldValue:true});a.id="new";print(o.takeRecords()[0].oldValue);',
    characterData:
      'o.observe(text,{characterData:true});text.data="two";print(o.takeRecords()[0].type);',
    characterDataOldValue:
      'o.observe(text,{characterDataOldValue:true});text.data="two";print(o.takeRecords()[0].oldValue);',
    childList:
      'o.observe(root,{childList:true});b.remove();a.id="x";print(o.takeRecords().length);',
    subtree:
      'o.observe(root,{subtree:true,characterData:true});text.data="two";print(o.takeRecords()[0].target===text);'
  });
  const host = tree + 'const shadow=root.attachShadow({mode:"open"});';
  run(
    "ShadowRoot",
    host + "print(shadow instanceof ShadowRoot,shadow===root.shadowRoot);"
  );
  group("ShadowRoot", host, {
    prototype: "print(Object.getPrototypeOf(shadow)===ShadowRoot.prototype);",
    mode: "print(shadow.mode);",
    host: "print(shadow.host===root,shadow.parentNode);",
    innerHTML:
      'shadow.innerHTML="<b>one</b>";print(shadow.firstChild!.nodeName,shadow.innerHTML,root.firstChild===a);',
    getHTML: "shadow.appendChild(text);print(shadow.getHTML());",
    setHTMLUnsafe:
      'shadow.setHTMLUnsafe("<b>text</b>");print(shadow.childNodes.length,shadow.textContent);',
    clonable:
      "print(shadow.clonable,(root.cloneNode(true) as HTMLElement).shadowRoot);",
    delegatesFocus: "print(shadow.delegatesFocus);",
    serializable: "print(shadow.serializable);",
    slotAssignment: "print(shadow.slotAssignment);",
    addEventListener:
      'let count=0;shadow.addEventListener("edit",()=>count++);shadow.appendChild(text);text.dispatchEvent(new Event("edit",{bubbles:true}));print(count);',
    removeEventListener:
      'let count=0;const listen=()=>count++;shadow.addEventListener("edit",listen);shadow.dispatchEvent(new Event("edit"));shadow.removeEventListener("edit",listen);shadow.dispatchEvent(new Event("edit"));print(count);',
    onslotchange:
      'let count=0;shadow.onslotchange=()=>count++;shadow.dispatchEvent(new Event("slotchange"));print(count);'
  });
  group("ShadowRootInit", tree, {
    mode: 'const s=root.attachShadow({mode:"closed"});print(s.mode,root.shadowRoot);',
    clonable:
      'const sh=root.attachShadow({mode:"open",clonable:true});sh.appendChild(text);const copy=(root.cloneNode(true) as HTMLElement).shadowRoot!;text.data="edited";print(copy!==sh,copy.textContent,(root.cloneNode(false) as HTMLElement).shadowRoot!.textContent);',
    delegatesFocus:
      'document.body.append(root);const sh=root.attachShadow({mode:"open",delegatesFocus:true});const input=document.createElement("input");sh.append(input);root.focus();print(sh.delegatesFocus,sh.activeElement===input,document.activeElement===root);root.blur();print(sh.activeElement===null);',
    serializable:
      'print(root.attachShadow({mode:"open",serializable:true}).serializable);',
    slotAssignment:
      'print(root.attachShadow({mode:"open",slotAssignment:"manual"}).slotAssignment);'
  });
  const slot = host + 'const s=document.createElement("slot");shadow.appendChild(s);';
  run(
    "Slottable.assignedSlot",
    slot + "print(a.assignedSlot===s);s.remove();print(a.assignedSlot);"
  );
  run(
    "HTMLSlotElement.assignedNodes",
    slot +
      "root.appendChild(text);print(s.assignedNodes().length,s.assignedNodes()[2]===text);"
  );
  run(
    "HTMLSlotElement.assignedElements",
    slot +
      "root.appendChild(text);print(s.assignedElements().length,s.assignedElements()[0]===a);"
  );
  run(
    "HTMLSlotElement.assign",
    tree +
      'const sh=root.attachShadow({mode:"open",slotAssignment:"manual"}),s=document.createElement("slot");sh.appendChild(s);const other=document.createElement("slot");sh.append(other);s.assign(b,a,b);const saved=s.assignedElements();other.assign(a);print(saved.length,saved[0]===b,saved[1]===a,s.assignedNodes().length,a.assignedSlot===other);'
  );
  run(
    "ShadowRootEventMap.slotchange",
    slot +
      'shadow.addEventListener("slotchange",e=>print(e.type,e.target===s));s.dispatchEvent(new Event("slotchange",{bubbles:true}));'
  );
  run(
    "HTMLTemplateElement.content",
    'const t=document.createElement("template");t.innerHTML="<b>one</b>";print(t.childNodes.length,t.content.childNodes.length,t.content.textContent);'
  );
  run(
    "Element.slot",
    tree +
      'a.slot="x";print(a.getAttribute("slot"));a.setAttribute("slot","y");print(a.slot);'
  );
  run(
    "Element.part",
    tree +
      'a.part.add("leaf");print(a.getAttribute("part"));a.setAttribute("part","red blue");print(a.part.length);'
  );
  sanitizerProbes(p);
}

// The pinned DOM types declare only the one-argument setHTMLUnsafe overload.
// Use Reflect.apply to pass a real Sanitizer through the browser's options.
function sanitizerProbes(p: Probes) {
  const { run } = browserProbes(p);
  const env = `const S=window.Sanitizer;`;
  run(
    "Sanitizer",
    env +
      `for(const cfg of [{elements:[],removeElements:[]},{attributes:[],removeAttributes:[]}]){try{new S(cfg);print('accepted');}catch(e){print(e instanceof TypeError);}}`
  );
  run(
    "Sanitizer.get",
    env +
      `const s=new S({elements:['b'],comments:true});const a=s.get();a.elements!.length=0;print(s.get().elements!.length,s.get().comments,a===s.get());`
  );
  const target = `const el=document.createElement('div');`;
  for (const [key, value] of [
    ["elements", "b"],
    ["removeElements", "q"],
    ["attributes", "title"],
    ["removeAttributes", "lang"]
  ]) {
    const markup = key.toLowerCase().includes("elements")
      ? "<b>keep</b><q>drop</q>"
      : '<b title="keep" lang="de">text</b>';
    run(
      "SanitizerConfig." + key,
      env +
        target +
        `const names=['${value}'];const s=new S({${key}:names});names.push('other');const a=s.get().${key}!;print(a.length,(a[0] as {name:string}).name,(a[0] as {namespace:string|null}).namespace);Reflect.apply(el.setHTMLUnsafe,el,['${markup}',{sanitizer:s}]);print(el.innerHTML);`
    );
  }
  run(
    "SanitizerConfig.comments",
    env +
      target +
      `for(const comments of [true,false]){const s=new S({comments});Reflect.apply(el.setHTMLUnsafe,el,['one<!--two-->three',{sanitizer:s}]);print(s.get().comments,el.innerHTML);}`
  );
  for (const [kind, key, name, namespace] of [
    ["Element", "removeElements", "circle", "http://www.w3.org/2000/svg"],
    ["Attribute", "removeAttributes", "href", "http://www.w3.org/1999/xlink"]
  ]) {
    for (const prop of ["name", "namespace"]) {
      run(
        `Sanitizer${kind}Namespace.${prop}`,
        env +
          `const item={name:'${name}',namespace:'${namespace}'};const s=new S({${key}:[item]});item.${prop}='changed';const entry=s.get().${key}![0] as {name:string,namespace:string|null};print(entry.${prop});`
      );
    }
  }
}
