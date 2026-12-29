import { verify } from "./api.ts";

verify(
  [
    "Window.customElements",
    "interface/CustomElementRegistry",
    "callback/CustomElementConstructor",
    "CustomElementRegistry.define(name, constructor, options)",
    "CustomElementRegistry.get(name)",
    "CustomElementRegistry.getName(constructor)",
    "CustomElementRegistry.upgrade(root)"
  ],
  `const registry=window.customElements;const box=document.createElement('x-box');class Box extends HTMLElement{constructor(){super();this.ready=true;}}registry.define('x-box',Box);const pending=!(box instanceof Box);registry.upgrade(box);print(pending && box instanceof Box && box.ready && registry.get('x-box')===Box && registry.getName(Box)==='x-box');`
);
verify(
  ["CustomElementRegistry.whenDefined(name)"],
  `const p=customElements.whenDefined('x-box');class Box extends HTMLElement{}customElements.define('x-box',Box);p.then(c=>print(c===Box));`
);
verify(
  [
    "dictionary/ElementDefinitionOptions",
    "dict-member/ElementDefinitionOptions.extends"
  ],
  `class Action extends HTMLButtonElement{}customElements.define('x-action',Action,{extends:'button'});const b=document.createElement('button',{is:'x-action'});print(b instanceof Action && b.localName==='button' && !(document.createElement('x-action') instanceof Action));`
);
verify(
  ["CustomElementRegistry.initialize(root)"],
  `const host=document.createElement('div');const root=host.attachShadow({mode:'open',customElementRegistry:null});root.innerHTML='<x-box></x-box>';const registry=new CustomElementRegistry();class Box extends HTMLElement {}registry.define('x-box',Box);registry.initialize(root);print(root.customElementRegistry===registry && root.firstChild instanceof Box && customElements.get('x-box')===undefined);`
);
const field = `class Field extends HTMLElement{static formAssociated=true;constructor(){super();this.api=this.attachInternals();}}customElements.define('x-field',Field);const form=document.createElement('form');form.innerHTML='<label for="item">Item</label><x-field name="item" id="item"></x-field>';document.body.append(form);const el=form.lastElementChild;const i=el.api;`;
verify(
  [
    "interface/ElementInternals",
    "HTMLElement.attachInternals()",
    "ElementInternals.form",
    "ElementInternals.labels",
    "ElementInternals.setFormValue(value, state)",
    "event/HTMLElement.formdata"
  ],
  field +
    `let value='';form.addEventListener('formdata',e=>{value=e.formData.get('item');});i.setFormValue('ok','saved');const data=new FormData(form);print(i.form===form && i.labels.length===1 && i.labels[0]===form.firstChild && value==='ok' && data.get('item')==='ok');`
);
verify(
  // The inventory links HTMLElement.states to #dom-elementinternals-states.
  ["ElementInternals.shadowRoot", "interface/CustomStateSet", "HTMLElement.states"],
  field +
    `const root=el.attachShadow({mode:'closed'});i.states.add('busy');const busy=el.matches(':state(busy)');i.states.delete('busy');print(el.shadowRoot===null && i.shadowRoot===root && busy && !el.matches(':state(busy)'));`
);
verify(
  [
    "ElementInternals.willValidate",
    "ElementInternals.validationMessage",
    "ElementInternals.validity",
    "ElementInternals.setValidity(flags, message, anchor)",
    "ElementInternals.checkValidity()",
    "ElementInternals.reportValidity()",
    "dictionary/ValidityStateFlags",
    "ValidityState.badInput",
    "ValidityState.tooLong",
    "ValidityState.tooShort"
  ],
  field +
    `let invalid=0;el.addEventListener('invalid',e=>{invalid++;e.preventDefault();});i.setValidity({badInput:true,tooLong:true},'bad');const first=i.willValidate && !i.checkValidity() && i.validity.badInput && i.validity.tooLong && !i.validity.tooShort && i.validationMessage==='bad';i.setValidity({tooShort:true},'short');const second=!i.reportValidity() && !i.validity.badInput && !i.validity.tooLong && i.validity.tooShort;i.setValidity({});el.setAttribute('disabled','');print(first && second && invalid===2 && i.validity.valid && i.validationMessage==='' && !i.willValidate);`
);
verify(
  [
    "ShadowRoot.innerHTML",
    "ShadowRoot.getHTML(options)",
    "Element.getHTML(options)",
    "dictionary/GetHTMLOptions",
    "dict-member/GetHTMLOptions.serializableShadowRoots",
    "dict-member/GetHTMLOptions.shadowRoots"
  ],
  `const host=document.createElement('div');const root=host.attachShadow({mode:'closed',serializable:true});root.innerHTML='<i>a&amp;b</i>';const expected=host.getHTML({shadowRoots:[root]});print(host.getHTML()==='' && root.getHTML()==='<i>a&amp;b</i>' && root.innerHTML===root.getHTML() && expected.includes('<template shadowrootmode="closed"') && expected.includes('<i>a&amp;b</i>') && host.getHTML({serializableShadowRoots:true})===expected);`
);
verify(
  ["sections/obsolete.html#the-marquee-element"],
  `const m=document.createElement('marquee');const defaults=m.loop===-1 && m.scrollAmount===6 && m.scrollDelay===85;m.setAttribute('loop','0');m.setAttribute('scrollamount','-1');m.setAttribute('scrolldelay','12');print(defaults && m.loop===-1 && m.scrollAmount===6 && m.scrollDelay===12);`
);
