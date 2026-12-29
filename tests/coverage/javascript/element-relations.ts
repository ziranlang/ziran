import type { browserProbes } from "./browser.ts";

const nodes = `const el=document.createElement('div');const a=document.createElement('span');const b=document.createElement('span');a.id='alpha';b.id='beta';document.body.append(el,a,b);`;

export function elementRelations({ run }: ReturnType<typeof browserProbes>) {
  for (const [key, attr] of [
    ["ariaControlsElements", "controls"],
    ["ariaDescribedByElements", "describedby"],
    ["ariaDetailsElements", "details"],
    ["ariaErrorMessageElements", "errormessage"],
    ["ariaFlowToElements", "flowto"],
    ["ariaLabelledByElements", "labelledby"]
  ]) {
    run(
      "ARIAMixin." + key,
      nodes +
        `el.setAttribute('aria-${attr}','beta missing alpha');const refs=el.${key}!;print(refs.length,refs[0]===b,refs[1]===a,Object.isFrozen(refs));el.${key}=[a];print(el.${key}![0]===a,el.getAttribute('aria-${attr}'),refs.length);`
    );
  }
  run(
    "ARIAMixin.ariaActiveDescendantElement",
    nodes +
      `el.setAttribute('aria-activedescendant','beta');print(el.ariaActiveDescendantElement===b);el.ariaActiveDescendantElement=a;print(el.ariaActiveDescendantElement===a,el.getAttribute('aria-activedescendant')==='');el.ariaActiveDescendantElement=null;print(el.ariaActiveDescendantElement===null);`
  );
  for (const [key, property] of [
    ["checkOpacity", "opacity:0"],
    ["opacityProperty", "opacity:0"],
    ["checkVisibilityCSS", "visibility:hidden"],
    ["visibilityProperty", "visibility:hidden"],
    ["contentVisibilityAuto", "content-visibility:auto"]
  ]) {
    run(
      "CheckVisibilityOptions." + key,
      nodes +
        `el.style.cssText='width:20px;height:10px;${property}';let reads=0;const opts:CheckVisibilityOptions={get ${key}(){reads++;return true;}};print(el.checkVisibility(),el.checkVisibility(opts),reads);el.style.display='none';print(el.checkVisibility(opts));`
    );
  }
  run(
    "FocusOptions.preventScroll",
    nodes +
      `el.style.cssText='height:30px;overflow:auto';a.style.cssText='display:block;margin-top:150px;height:10px';a.tabIndex=0;el.appendChild(a);const opts:FocusOptions={preventScroll:true};a.focus(opts);print(document.activeElement===a,el.scrollTop);a.blur();a.focus({preventScroll:false});print(el.scrollTop>0);`
  );
  run(
    "FocusOptions.focusVisible",
    nodes +
      `a.tabIndex=0;let reads=0;const opts:FocusOptions={get focusVisible(){reads++;return true;}};a.focus(opts);print(reads,document.activeElement===a,a.matches(':focus-visible'));`
  );
  const shadow =
    nodes +
    `const root=el.attachShadow({mode:'open',serializable:true});root.innerHTML='<b>shadow</b>';el.innerHTML='<i>light</i>';`;
  run(
    "GetHTMLOptions.serializableShadowRoots",
    shadow +
      `const o:GetHTMLOptions={serializableShadowRoots:true};print(el.getHTML(),el.getHTML(o));`
  );
  run(
    "GetHTMLOptions.shadowRoots",
    shadow +
      `const o:GetHTMLOptions={shadowRoots:[root]};print(el.getHTML(o));o.shadowRoots=[];print(el.getHTML(o));`
  );
  run(
    "ImportNodeOptions.selfOnly",
    nodes +
      `el.append(a,b);const o:ImportNodeOptions={selfOnly:true};print(document.importNode(el,o).childNodes.length);o.selfOnly=false;print(document.importNode(el,o).childNodes.length);`
  );
  run(
    "ImportNodeOptions.customElementRegistry",
    nodes +
      `const registry=new window.CustomElementRegistry();let reads=0;const opts:ImportNodeOptions={get customElementRegistry(){reads++;return registry;}};const copy=document.importNode(el,opts);print(reads,copy.customElementRegistry===registry,copy.customElementRegistry===window.customElements);`
  );
  run(
    "HTMLButtonElement.command",
    `const el=document.createElement('button');el.command='--test';print(el.command,el.getAttribute('command'));el.command='invalid';print(el.command,el.getAttribute('command'));`
  );
  run(
    "HTMLButtonElement.commandForElement",
    nodes +
      `const button=document.createElement('button');el.appendChild(button);button.setAttribute('commandfor','alpha');print(button.commandForElement===a);button.commandForElement=b;print(button.commandForElement===b,button.getAttribute('commandfor')==='');`
  );
  const property = `const o:PropertyDefinition={name:'--sample-color',syntax:'<color>',inherits:false,initialValue:'red'};`;
  run(
    "CSS.registerProperty",
    property +
      `window.CSS.registerProperty(o);try{window.CSS.registerProperty(o);}catch(e){print((e as Error).name);}`
  );
  for (const key of ["name", "syntax", "inherits", "initialValue"]) {
    const change: Record<string, string> = {
      name: `o.name='bad';`,
      syntax: `o.syntax='<unknown>';`,
      inherits: `o.inherits=true;`,
      initialValue: `o.initialValue='blue';`
    };
    run(
      "PropertyDefinition." + key,
      nodes +
        property +
        `el.appendChild(a);el.style.setProperty('--sample-color','lime');${change[key]}try{window.CSS.registerProperty(o);print(window.getComputedStyle(a).getPropertyValue('--sample-color'));}catch(e){print((e as Error).name);}`
    );
  }
}
