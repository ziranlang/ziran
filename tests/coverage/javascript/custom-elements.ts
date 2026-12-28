import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function customElementsProbes(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `class Item extends HTMLElement {}const r=customElements;const name='x-item';`;
  const define = `r.define(name,Item);`;
  group("CustomElementRegistry", setup, {
    define: `${define}print(document.createElement(name) instanceof Item);try{r.define('x-alt',Item);}catch(e){print((e as Error).name);}try{r.define('invalid',class extends HTMLElement {});}catch(e){print((e as Error).name);}`,
    get: `print(r.get(name));${define}print(r.get(name)===Item,r.get('X-ITEM'));`,
    getName: `print(r.getName(Item));${define}print(r.getName(Item));`,
    upgrade: `const e=document.createElement(name);${define}print(e instanceof Item);r.upgrade(e);print(e instanceof Item,e.localName);`
  });
  run(
    "CustomElementRegistry.whenDefined",
    setup +
      `const a=r.whenDefined(name);print(a===r.whenDefined(name),a instanceof Promise,Promise.resolve(a)===a);${define}print((await a)===Item,(await r.whenDefined(name))===Item);`,
    true
  );
  run(
    "CustomElementRegistry.prototype",
    `print(Object.getPrototypeOf(customElements)===CustomElementRegistry.prototype, Object.getPrototypeOf(new CustomElementRegistry())===CustomElementRegistry.prototype);`
  );
  const scoped = `const reg=new CustomElementRegistry();class Card extends HTMLElement {}reg.define('x-card',Card);`;
  run(
    "CustomElementRegistry",
    scoped +
      `print(reg!==customElements,reg.get('x-card')===Card,customElements.get('x-card'));`
  );
  run(
    "CustomElementRegistry.initialize",
    scoped +
      `const root=document.createElement('div').attachShadow({mode:'open',customElementRegistry:null});root.innerHTML='<x-card></x-card>';const e=root.firstElementChild!;print(e instanceof Card);reg.initialize(root);print(e instanceof Card,e.customElementRegistry===reg);`
  );
  run(
    "ElementCreationOptions.customElementRegistry",
    scoped +
      `const e=document.createElement('x-card',{customElementRegistry:reg});print(e instanceof Card,e.customElementRegistry===reg,document.createElement('x-card') instanceof Card);`
  );
  const shadow =
    scoped +
    `const root=document.createElement('div').attachShadow({mode:'open',customElementRegistry:reg});root.innerHTML='<x-card></x-card>';`;
  run(
    "ShadowRootInit.customElementRegistry",
    shadow +
      `print(root.customElementRegistry===reg,root.firstElementChild instanceof Card);`
  );
  run(
    "DocumentOrShadowRoot.customElementRegistry",
    shadow +
      `print(document.customElementRegistry===customElements,root.customElementRegistry===reg,root.customElementRegistry===document.customElementRegistry);`
  );
  run(
    "Element.customElementRegistry",
    shadow +
      `print(root.firstElementChild!.customElementRegistry===reg,document.createElement('div').customElementRegistry===customElements);`
  );
  const button = `class Action extends HTMLButtonElement {}customElements.define('x-action',Action,{extends:'button'});`;
  run(
    "ElementDefinitionOptions.extends",
    button +
      `print(document.createElement('button',{is:'x-action'}) instanceof Action,document.createElement('x-action') instanceof Action);`
  );
  run(
    "ElementCreationOptions.is",
    button +
      `const b=document.createElement('button',{is:'x-action'});print(b instanceof Action,b.localName,b.getAttribute('is'),document.createElement('button') instanceof Action);`
  );
  const field = `class Field extends HTMLElement {static formAssociated=true;}customElements.define('x-field',Field);const el=document.createElement('x-field');const i=el.attachInternals();`;
  run(
    "HTMLElement.attachInternals",
    field +
      `print(i.shadowRoot);try{el.attachInternals();}catch(e){print((e as Error).name);}`
  );
  for (const [name, value] of [
    ["ElementInternals", "i"],
    ["CustomStateSet", "i.states"]
  ]) {
    run(
      name,
      field +
        `print(${value} instanceof ${name}, Object.prototype.toString.call(${value}));`
    );
    run(
      name + ".prototype",
      field +
        `print(Object.getPrototypeOf(${value})===${name}.prototype,${name}.prototype.constructor===${name});`
    );
  }
  run(
    "CustomStateSet.forEach",
    field +
      `const states=i.states;states.add('ready');states.add('busy');states.add('old');const seen:string[]=[];const owner={};states.forEach(function(this:object,value,key,set){seen.push([value,key,set===states,this===owner].join());if(value==='ready'){states.delete('old');states.add('new');}},owner);print(seen.join('|'));`
  );
  const form = `const f=document.createElement('form');el.setAttribute('name','option');f.appendChild(el);document.body.appendChild(f);`;
  const invalid = `i.setValidity({customError:true},'choose');`;
  const clear = `i.setValidity({});`;
  group("ElementInternals", field, {
    form: `print(i.form);${form}print(i.form===f);el.remove();print(i.form);`,
    labels: `const label=document.createElement('label');document.body.appendChild(label);label.appendChild(el);print(i.labels.length,i.labels[0]===label);el.remove();print(i.labels.length);`,
    shadowRoot: `print(i.shadowRoot);const root=el.attachShadow({mode:'closed'});print(i.shadowRoot===root,el.shadowRoot);`,
    states: `const s=i.states;s.add('busy');s.add('busy');print(s===i.states,s.size,el.matches(':state(busy)'));print(s.delete('busy'),s.has('busy'),el.matches(':state(busy)'));`,
    setFormValue: `${form}i.setFormValue('a');print(new FormData(f).get('option'));i.setFormValue('b');print(new FormData(f).get('option'));i.setFormValue(null);print(new FormData(f).has('option'));`,
    willValidate: `print(i.willValidate);el.setAttribute('disabled','');print(i.willValidate);el.removeAttribute('disabled');print(i.willValidate);`,
    setValidity: `try{i.setValidity({valueMissing:true});}catch(e){print((e as Error).name);}i.setValidity({valueMissing:true},'missing');print(i.validity.valueMissing);${clear}print(i.validity.valid);`,
    validity: `const v=i.validity;print(v.valid);${invalid}print(v===i.validity,v.valid,v.customError);${clear}print(v.valid,v.customError);`,
    validationMessage: `print(i.validationMessage==='');${invalid}print(i.validationMessage);${clear}print(i.validationMessage==='');`
  });
  for (const method of ["checkValidity", "reportValidity"]) {
    run(
      "ElementInternals." + method,
      field +
        `let n=0;el.addEventListener('invalid',e=>{e.preventDefault();n++;});${invalid}print(i.${method}(),n);${clear}print(i.${method}(),n);`
    );
  }
  for (const flag of ["badInput", "tooLong", "tooShort"]) {
    run(
      "ValidityState." + flag,
      field +
        `const v=i.validity;print(v.${flag});i.setValidity({${flag}:true},'invalid');print(v.${flag},v.valid);${clear}print(v.${flag},v.valid);`
    );
  }
  for (const flag of [
    "badInput",
    "customError",
    "patternMismatch",
    "rangeOverflow",
    "rangeUnderflow",
    "stepMismatch",
    "tooLong",
    "tooShort",
    "typeMismatch",
    "valueMissing"
  ]) {
    run(
      "ValidityStateFlags." + flag,
      field +
        `const flags={${flag}:true};i.setValidity(flags,'invalid');flags.${flag}=false;print(i.validity.${flag},i.validity.valid,i.validationMessage);i.setValidity(flags);print(i.validity.${flag},i.validity.valid);`
    );
  }
}
