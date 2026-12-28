import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function forms(p: Probes) {
  function run(feature: string, body: string) {
    p.run(feature, body);
    p.programs[p.programs.length - 1].browser = true;
  }
  function group(name: string, setup: string, cases: Record<string, string>) {
    for (const [key, body] of Object.entries(cases)) {
      run(`${name}.${key}`, setup + body);
    }
  }
  // Keep forms detached except when testing focus after validation.
  const form = 'const f=document.createElement("form");';
  const controls = {
    Input: "input",
    TextArea: "textarea",
    Button: "button",
    Select: "select",
    Object: "object",
    FieldSet: "fieldset",
    Output: "output"
  };
  for (const [kind, tag] of Object.entries(controls)) {
    const owner = `HTML${kind}Element`;
    const start = form + `const e=document.createElement("${tag}");f.appendChild(e);`;
    const custom = 'e.setCustomValidity("check this");';
    group(owner, start, {
      form: "print(e.form===f);e.remove();print(e.form);",
      checkValidity: `print(e.checkValidity());${custom}print(e.checkValidity());`,
      reportValidity: `print(e.reportValidity());${custom}e.addEventListener("invalid",ev=>ev.preventDefault());print(e.reportValidity());`,
      setCustomValidity: `${custom}print(e.validity.customError);e.setCustomValidity("");print(e.validity.customError);`,
      validationMessage: `${custom}print(e.validationMessage);e.setCustomValidity("");print(e.validationMessage);`,
      validity: `const state=e.validity;print(state.valid);${custom}print(state.valid,state===e.validity);`,
      willValidate:
        'print(e.willValidate);e.setAttribute("disabled","");print(e.willValidate);'
    });
    if (tag !== "object") {
      run(
        owner + ".type",
        start + 'print(e.type);e.setAttribute("type","button");print(e.type);'
      );
    }
    if (["input", "textarea", "button", "output", "select"].includes(tag)) {
      run(
        owner + ".labels",
        start +
          'const label=document.createElement("label");f.appendChild(label);label.appendChild(e);print(e.labels!.length,e.labels![0]===label);'
      );
    }
    if (["input", "textarea", "select"].includes(tag)) {
      run(
        owner + ".autocomplete",
        start +
          'e.autocomplete="given-name";print(e.autocomplete,e.getAttribute("autocomplete"));e.setAttribute("autocomplete","family-name");print(e.autocomplete);'
      );
    }
    if (tag === "input" || tag === "textarea") {
      group(owner, start + 'e.value="abcdef";', {
        value: 'print(e.value);e.value="new";print(e.value,e.defaultValue);',
        select: "e.select();print(e.selectionStart,e.selectionEnd);",
        setRangeText:
          'e.setRangeText("ABC",1,3,"select");print(e.value,e.selectionStart,e.selectionEnd);',
        setSelectionRange:
          'e.setSelectionRange(2,30,"backward");print(e.selectionStart,e.selectionEnd,e.selectionDirection);',
        selectionStart: "e.selectionStart=1;print(e.selectionStart,e.selectionEnd);",
        selectionEnd: "e.selectionEnd=4;print(e.selectionStart,e.selectionEnd);",
        selectionDirection:
          'e.setSelectionRange(0,2);e.selectionDirection="backward";print(e.selectionDirection);'
      });
    }
  }
  const input = form + 'const e=document.createElement("input");f.appendChild(e);';
  group("HTMLInputElement", input, {
    checked:
      'e.type="checkbox";e.checked=true;print(e.checked,e.defaultChecked);f.reset();print(e.checked);',
    files: 'print(e.files);e.type="file";print(e.files!.length,e.files!.item(0));',
    indeterminate:
      'e.type="checkbox";e.indeterminate=true;print(e.indeterminate,e.checked);',
    list: 'const list=document.createElement("datalist");list.id="known";f.appendChild(list);e.setAttribute("list","known");print(e.list===list);',
    stepDown: 'e.type="number";e.value="10";e.step="2";e.stepDown(3);print(e.value);',
    stepUp: 'e.type="number";e.value="1";e.step="0.5";e.stepUp(3);print(e.value);',
    valueAsDate:
      'e.type="date";e.value="2024-02-29";print(e.valueAsDate!.toISOString());',
    valueAsNumber:
      'e.type="number";e.value="3.5";print(e.valueAsNumber);e.valueAsNumber=12;print(e.value);'
  });
  group("HTMLTextAreaElement", 'const e=document.createElement("textarea");', {
    textLength: 'e.value="A🙂";print(e.textLength);',
    defaultValue:
      'e.defaultValue="initial";e.value="changed";print(e.defaultValue,e.value,e.textContent);'
  });
  group("HTMLFormElement", input, {
    "[Symbol.iterator]":
      "const it=f[Symbol.iterator]();print(it.next().value===e,it.next().done);",
    elements:
      "const items=f.elements;print(items.length,items[0]===e);e.remove();print(items.length);",
    length: "print(f.length);e.remove();print(f.length);",
    method: 'print(f.method);f.method="POST";print(f.method,f.getAttribute("method"));',
    autocomplete:
      'f.autocomplete="off";print(f.autocomplete,f.getAttribute("autocomplete"));',
    encoding: 'f.encoding="multipart/form-data";print(f.encoding,f.enctype);',
    enctype: 'f.enctype="text/plain";print(f.enctype,f.getAttribute("enctype"));',
    reset: 'e.defaultValue="initial";e.value="updated";f.reset();print(e.value);',
    checkValidity:
      'e.required=true;print(f.checkValidity());e.value="yes";print(f.checkValidity());',
    reportValidity: `document.body.appendChild(f);const second=document.createElement('input');f.appendChild(second);
      e.required=second.required=true;let n=0;e.addEventListener('invalid',ev=>{n++;ev.preventDefault();});
      print(f.checkValidity(),document.activeElement===second,n);
      print(f.reportValidity(),document.activeElement===second,n);
      e.value=second.value='yes';print(f.reportValidity(),n);`,
    relList:
      'f.rel="external next";f.relList.add("prev");print(f.rel,f.relList.length);'
  });
  const label =
    input +
    'const l=document.createElement("label");f.appendChild(l);l.appendChild(e);';
  run(
    "HTMLLabelElement.control",
    label + "print(l.control===e);e.remove();print(l.control);"
  );
  run("HTMLLabelElement.form", label + "print(l.form===f);e.remove();print(l.form);");
  run(
    "HTMLFieldSetElement.elements",
    input +
      'const g=document.createElement("fieldset");f.appendChild(g);g.appendChild(e);print(g.elements[0]===e,g.elements.length);'
  );
  run(
    "HTMLLegendElement.form",
    input +
      'const g=document.createElement("fieldset"),l=document.createElement("legend");f.appendChild(g);g.appendChild(l);print(l.form===f);'
  );
  run(
    "HTMLFormControlsCollection",
    input + "print(f.elements instanceof HTMLFormControlsCollection,f.elements.length);"
  );
  group("HTMLFormControlsCollection", input, {
    prototype:
      "print(Object.getPrototypeOf(f.elements)===HTMLFormControlsCollection.prototype);",
    namedItem:
      'e.name="entry";print(f.elements.namedItem("entry")===e,f.elements.namedItem("absent"));'
  });
  const options =
    form +
    'const el=document.createElement("select"),a=document.createElement("option"),b=document.createElement("option");a.value="red";b.value="blue";a.id="choice";el.appendChild(a);el.appendChild(b);f.appendChild(el);';
  group("HTMLSelectElement", options, {
    "[Symbol.iterator]":
      "const it=el[Symbol.iterator]();print(it.next().value===a,it.next().value===b,it.next().done);",
    add: 'const c=document.createElement("option");el.add(c,1);print(el.options[1]===c,el.length);',
    item: "print(el.item(1)===b,el.item(4));",
    length: "print(el.length);el.length=1;print(el.length,b.parentNode);",
    namedItem: 'print(el.namedItem("choice")===a,el.namedItem("none"));',
    options:
      "const options=el.options;print(options.length);a.remove();print(options[0]===b);",
    remove: "el.remove(0);print(el.options.length,el.value);",
    selectedIndex:
      "print(el.selectedIndex);el.selectedIndex=1;print(el.value,b.selected);",
    selectedOptions:
      "const selected=el.selectedOptions;print(selected.length,selected[0]===a);b.selected=true;print(selected[0]===b);",
    value:
      'el.value="blue";print(el.selectedIndex,el.value);el.value="missing";print(el.selectedIndex);'
  });
  group("HTMLOptionElement", options, {
    form: "print(a.form===f);a.remove();print(a.form);",
    index: "print(b.index);a.remove();print(b.index);",
    label:
      'a.text="Red";print(a.label);a.label="first";print(a.label,a.getAttribute("label"));',
    selected: "b.selected=true;print(a.selected,b.selected,el.value);",
    text: 'a.text="  two   words ";print(a.text,a.textContent);',
    value:
      'a.text="red fruit";print(a.value);a.removeAttribute("value");print(a.value);'
  });
  run(
    "HTMLOptionsCollection",
    options + "print(el.options instanceof HTMLOptionsCollection,el.options.length);"
  );
  group("HTMLOptionsCollection", options, {
    prototype:
      "print(Object.getPrototypeOf(el.options)===HTMLOptionsCollection.prototype);",
    add: 'const c=document.createElement("option");el.options.add(c,b);print(el.options[1]===c);',
    length: "el.options.length=1;print(el.length,el.options[0]===a);",
    remove: "el.options.remove(0);print(el.options.length,el.options[0]===b);",
    selectedIndex: "el.options.selectedIndex=1;print(el.value,b.selected);"
  });
  run(
    "HTMLDataListElement.options",
    options +
      'const list=document.createElement("datalist");list.appendChild(a);print(list.options.length,list.options[0]===a);'
  );
  run(
    "ValidityState",
    input +
      "e.required=true;print(e.validity instanceof ValidityState,e.validity.valid);"
  );
  group("ValidityState", input, {
    prototype: `const v=e.validity;print(Object.getPrototypeOf(v)===ValidityState.prototype);const get=Object.getOwnPropertyDescriptor(ValidityState.prototype,'valid')!.get!;print(get.call(v));try{get.call({});}catch(err){print((err as Error).name);}`,
    valueMissing:
      'e.required=true;print(e.validity.valueMissing);e.value="x";print(e.validity.valueMissing);',
    customError:
      'e.setCustomValidity("message");print(e.validity.customError);e.setCustomValidity("");print(e.validity.customError);',
    valid:
      'e.required=true;print(e.validity.valid);e.value="x";print(e.validity.valid);',
    patternMismatch:
      'e.pattern="[a-z]+";e.value="9";print(e.validity.patternMismatch);e.value="abc";print(e.validity.patternMismatch);',
    rangeOverflow:
      'e.type="number";e.max="3";e.value="4";print(e.validity.rangeOverflow);e.value="3";print(e.validity.rangeOverflow);',
    rangeUnderflow:
      'e.type="number";e.min="3";e.value="2";print(e.validity.rangeUnderflow);e.value="3";print(e.validity.rangeUnderflow);',
    stepMismatch:
      'e.type="number";e.step="2";e.value="3";print(e.validity.stepMismatch);e.value="4";print(e.validity.stepMismatch);',
    typeMismatch:
      'e.type="email";e.value="invalid";print(e.validity.typeMismatch);e.value="user@waozi.xyz";print(e.validity.typeMismatch);'
  });
}

export function formRanges(p: Probes) {
  const { run, group } = browserProbes(p);
  const meter = `const m=document.createElement('meter');`;
  const progress = `const p=document.createElement('progress');`;
  const output = `const f=document.createElement('form');const o=document.createElement('output');f.append(o);o.textContent='initial';`;
  group("HTMLMeterElement", meter, {
    min: `print(m.min,m.max);m.min=4;print(m.min,m.max,m.value,m.getAttribute('min'));m.setAttribute('min','bad');print(m.min);`,
    max: `m.min=-4;m.max=-6;print(m.max,m.getAttribute('max'));m.max=2.5;print(m.max);try{m.max=Infinity;}catch(e){print((e as Error).name);}print(m.max);`,
    value: `print(m.value);m.min=-4;m.max=6;m.value=9;print(m.value,m.getAttribute('value'));m.value=-5;print(m.value);m.setAttribute('value','2.25');print(m.value);for(const v of [' 1.5','+2','4px','0x2','1.2e+1','3e','0.75 ']){m.setAttribute('value',v);print(m.value);}`,
    low: `m.min=2;m.max=8;print(m.low);m.low=10;print(m.low,m.getAttribute('low'));m.low=-3;print(m.low);`,
    high: `m.max=10;m.low=4;print(m.high);m.high=2;print(m.high,m.getAttribute('high'));m.high=12;print(m.high);`,
    optimum: `m.min=-2;m.max=6;print(m.optimum);m.optimum=15;print(m.optimum,m.getAttribute('optimum'));m.optimum=-8;print(m.optimum);m.removeAttribute('optimum');print(m.optimum);`
  });
  group("HTMLProgressElement", progress, {
    max: `print(p.max);p.max=8;p.max=0;print(p.max,p.getAttribute('max'));p.setAttribute('max','-10');print(p.max);p.max=2.5;print(p.max);`,
    value: `print(p.value,p.hasAttribute('value'));p.value=2;print(p.value,p.getAttribute('value'));p.value=-3;print(p.value,p.getAttribute('value'));try{p.value=NaN;}catch(e){print((e as Error).name);}`,
    position: `print(p.position);p.max=8;p.value=2;print(p.position);p.value=18;print(p.position);p.removeAttribute('value');print(p.position);p.setAttribute('value','bad');print(p.position);`
  });
  for (const [name, tag] of [
    ["HTMLMeterElement", "meter"],
    ["HTMLProgressElement", "progress"]
  ]) {
    run(
      name + ".labels",
      `const e=document.createElement('${tag}');const labels=e.labels;const wrapper=document.createElement('label');wrapper.append(e);print(labels.length,labels[0]===wrapper,e.labels===labels);const form=document.createElement('form');form.append(wrapper);print(labels.length,labels[0]===wrapper);document.body.append(form);print(labels.length,labels[0]===wrapper);e.remove();print(labels.length);`
    );
  }
  group("HTMLOutputElement", output, {
    value: `print(o.value);o.value='changed';print(o.textContent,o.defaultValue,o.hasAttribute('value'));o.textContent='other';print(o.value,o.defaultValue);f.reset();print(o.value,o.defaultValue);`,
    defaultValue: `print(o.defaultValue);o.defaultValue='default';print(o.value,o.textContent);o.value='live';o.defaultValue='reset';print(o.value,o.defaultValue);f.reset();print(o.value,o.defaultValue);o.textContent='next';print(o.defaultValue);`,
    htmlFor: `const l=o.htmlFor;o.setAttribute('for','a b a');print(l===o.htmlFor,l.length,l[1]);l.remove('a');print(o.getAttribute('for'));`
  });
  run(
    "HTMLMapElement.areas",
    `const m=document.createElement('map');const list=m.areas;const a=document.createElement('area');m.append(a);print(list===m.areas,list.length,list[0]===a);a.remove();print(list.length);`
  );
}
