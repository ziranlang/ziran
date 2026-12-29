import { verify } from "./api.ts";

verify(
  [
    "HTMLSlotElement.assign(...nodes)",
    "HTMLSlotElement.assignedNodes(options)",
    "HTMLSlotElement.assignedElements(options)"
  ],
  `const host=document.createElement('div');const root=host.attachShadow({mode:'open',slotAssignment:'manual'});const s=document.createElement('slot');root.append(s);const a=document.createElement('em');const t=document.createTextNode('test');host.append(a,t);s.assign(t,a,t);const nodes=s.assignedNodes();const elements=s.assignedElements();s.assign(a);print(nodes.length===2 && nodes[0]===t && nodes[1]===a && elements.length===1 && elements[0]===a && s.assignedNodes().length===1);`
);
verify(
  ["dictionary/AssignedNodesOptions", "dict-member/AssignedNodeOptions.flatten"],
  `const host=document.createElement('div');const root=host.attachShadow({mode:'open'});root.innerHTML='<slot><slot name="part"></slot></slot>';const s=root.firstElementChild;const a=document.createElement('i');a.slot='part';host.append(a);print(s.assignedNodes({flatten:false}).length===0 && s.assignedElements({flatten:true})[0]===a);`
);
verify(
  [
    "HTMLScriptElement.text",
    "HTMLScriptElement.innerText",
    "HTMLScriptElement.textContent",
    "typedef/HTMLOrSVGScriptElement"
  ],
  `const a=document.createElement('script');a.text='one';const first=a.textContent;a.textContent='two';const second=a.innerText;a.innerText='three';print(first==='one' && second==='two' && a.text==='three' && a.firstChild.data==='three');`
);
verify(
  ["HTMLScriptElement.supports(type)"],
  `print(HTMLScriptElement.supports('module') && HTMLScriptElement.supports('classic') && !HTMLScriptElement.supports('MODULE'));`
);
verify(
  [
    "HTMLInputElement,HTMLButtonElement,HTMLSelectElement,HTMLTextAreaElement,HTMLOutputElement,HTMLProgressElement,HTMLMeterElement.labels"
  ],
  `const label=document.createElement('label');document.body.append(label);const ok=['input','button','select','textarea','output','progress','meter'].every(tag=>{const a=document.createElement(tag);const list=a.labels;label.append(a);const hit=list.length===1 && list[0]===label;a.remove();return hit && list.length===0;});print(ok);`
);
verify(
  ["HTMLLegendElement.form", "HTMLFieldSetElement.type", "HTMLOutputElement.type"],
  `const f=document.createElement('form');f.innerHTML='<fieldset><legend>L</legend><output></output></fieldset>';const fs=f.firstElementChild;const l=fs.firstElementChild;const owner=l.form;l.remove();print(owner===f && l.form===null && fs.type==='fieldset' && fs.lastElementChild.type==='output');`
);
verify(
  ["HTMLButtonElement.type"],
  `const b=document.createElement('button');const initial=b.type;b.type='RESET';const reset=b.type;b.type='invalid';print(initial==='submit' && reset==='reset' && b.type==='submit');`
);
verify(
  [
    "HTMLButtonElement,HTMLInputElement.formEnctype",
    "HTMLButtonElement,HTMLInputElement.formMethod",
    "HTMLButtonElement,HTMLInputElement.formAction"
  ],
  `print(['input','button'].every(tag=>{const b=document.createElement(tag);b.formMethod='POST';b.formEnctype='TEXT/PLAIN';b.formAction='https://example.org/a b';return b.formMethod==='post' && b.formEnctype==='text/plain' && b.formAction==='https://example.org/a%20b';}));`
);

verify(
  ["HTMLInputElement,HTMLSelectElement,HTMLTextAreaElement.autocomplete"],
  `print(['input','select','textarea'].every(tag=>{const a=document.createElement(tag);a.autocomplete='SHIPPING   POSTAL-CODE';const val=a.autocomplete;a.autocomplete='invalid';return val==='shipping postal-code' && a.autocomplete==='';}));`
);

verify(
  ["interface/RadioNodeList", "RadioNodeList.value"],
  `const f=document.createElement('form');f.innerHTML='<input type=radio name=g value=a checked><input type=radio name=g value=b>';const g=f.elements.namedItem('g');const first=g.value;g.value='b';print(first==='a' && g.value==='b' && !g[0].checked && g[1].checked);`
);

verify(
  [
    "HTMLImageElement.complete",
    "HTMLImageElement.currentSrc",
    "HTMLImageElement.naturalHeight",
    "HTMLImageElement.naturalWidth",
    "typedef/HTMLOrSVGImageElement"
  ],
  `const a=document.createElement('img');print(a.complete && a.currentSrc==='' && a.naturalWidth===0 && a.naturalHeight===0 && a instanceof HTMLImageElement);`
);
verify(
  ["event/HTMLElement.command"],
  `const b=document.createElement('button');const p=document.createElement('div');p.popover='manual';document.body.append(b,p);b.commandForElement=p;let log='';p.addEventListener('command',e=>{if(e.source===b && e.cancelable && !e.bubbles)log+=e.command;if(e.command==='hide-popover')e.preventDefault();});b.command='--test';b.click();b.command='show-popover';b.click();b.command='hide-popover';b.click();print(log==='--testshow-popoverhide-popover' && p.matches(':popover-open'));`
);
for (const tag of ["script", "style", "link"]) {
  verify(
    [`HTML${tag[0].toUpperCase() + tag.slice(1)}Element.blocking`],
    `const a=document.createElement('${tag}');const list=a.blocking;list.add('render');const ok=list.supports('render') && a.getAttribute('blocking')==='render';a.removeAttribute('blocking');print(ok && list.length===0);`
  );
}
for (const [tag, member, prop, key, token] of [
  ["iframe", "HTMLIFrameElement.sandbox", "sandbox", "sandbox", "allow-scripts"],
  ["link", "HTMLLinkElement.sizes", "sizes", "sizes", "32x32"],
  ["output", "HTMLOutputElement.htmlFor", "htmlFor", "for", "field"]
]) {
  verify(
    [member],
    `const a=document.createElement('${tag}');const list=a.${prop};a.setAttribute('${key}','${token}');const live=list.contains('${token}');list.remove('${token}');print(live && a.getAttribute('${key}')==='');`
  );
}
verify(
  ["HTMLMapElement.areas"],
  `const m=document.createElement('map');const areas=m.areas;m.innerHTML='<area><div><area id="b"></div>';const b=areas.namedItem('b');const n=areas.length;b.remove();print(n===2 && areas.length===1 && b.id==='b');`
);
verify(
  ["HTMLInputElement.switch"],
  `const a=document.createElement('input');a.type='checkbox';const initial=a.switch===false;a.switch=true;const present=a.getAttribute('switch')==='';a.removeAttribute('switch');print(initial && present && !a.switch);`
);
// HTML §3.2.3 defines a reflected DOMString for scoped custom element registries.
verify(
  ["HTMLElement.htmlCustomElementRegistry"],
  `const a=document.createElement('div');a.setAttribute('customelementregistry','first');const reflected=a.htmlCustomElementRegistry==='first';a.htmlCustomElementRegistry='second';print(reflected && a.getAttribute('customelementregistry')==='second');`
);
// HTML §16.3 deliberately omits the old IDL member even with markup present.
verify(
  ["HTMLHeadElement.profile"],
  `const head=document.createElement('head');head.setAttribute('profile','https://example.com/profile');print(head.getAttribute('profile')==='https://example.com/profile' && head.profile===undefined && !('profile' in head) && !('profile' in window.HTMLHeadElement.prototype));`
);
