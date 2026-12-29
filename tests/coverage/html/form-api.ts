import { programs, verify } from "./api.ts";

function check(members: string[], body: string) {
  programs.push({
    features: members.map(
      (member) =>
        `DOM ${member.includes("/") ? member : (member.includes("(") ? "method/" : "attribute/") + member}`
    ),
    body,
    expected: "true"
  });
}

const editing = "HTMLInputElement,HTMLTextAreaElement";

function both(members: string[], steps: string) {
  check(
    members,
    ["input", "textarea"]
      .map(
        (tag) => `{
 const el=document.createElement("${tag}");el.value="abcdef";
 ${steps}
 if(!valid){ print(false);return; }
}`
      )
      .join("\n") + "\nprint(true);"
  );
}

both(
  [
    `${editing}.select()`,
    `${editing}.selectionStart`,
    `${editing}.selectionEnd`,
    `${editing}.selectionDirection`,
    `${editing}.setSelectionRange(start, end, direction)`
  ],
  `
 el.setSelectionRange(1,4,"backward");const range=el.selectionStart===1 && el.selectionEnd===4 && el.selectionDirection==="backward";
 el.select();const valid=range && el.selectionStart===0 && el.selectionEnd===6;`
);
for (const [mode, start, end] of [
  ["select", 2, 3],
  ["start", 2, 2],
  ["end", 3, 3],
  ["preserve", 1, 4]
]) {
  both(
    [
      `enum-value/SelectionMode.${mode}`,
      ...(mode === "select"
        ? [
            "enum/SelectionMode",
            `${editing}.setRangeText(replacement, start, end, selectMode)`
          ]
        : [])
    ],
    `el.setSelectionRange(1,5);el.setRangeText("x",2,4,"${mode}");const valid=el.value==="abxef" && el.selectionStart===${start} && el.selectionEnd===${end};`
  );
}
const controls =
  "HTMLObjectElement,HTMLInputElement,HTMLButtonElement,HTMLSelectElement,HTMLTextAreaElement,HTMLOutputElement,HTMLFieldSetElement";
const input = `const el=document.createElement("input");`;
for (const [flag, attrs, bad, good] of [
  ["typeMismatch", "type=email", "x", "a@b.com"],
  ["patternMismatch", "pattern=[a-z]+", "123", "abc"],
  ["stepMismatch", "type=number min=0 step=3", "2", "3"],
  ["rangeOverflow", "type=number max=3", "4", "2"],
  ["rangeUnderflow", "type=number min=3", "2", "4"],
  ["valueMissing", "required", "", "ok"]
]) {
  check(
    [`ValidityState.${flag}`],
    `const host=document.createElement("div");host.innerHTML="<input ${attrs}>";const el=host.firstChild;
 el.value="${bad}"; const rejected=el.validity.${flag} && !el.checkValidity();el.value="${good}";print(rejected && !el.validity.${flag} && el.checkValidity());`
  );
}
check(
  [
    "interface/ValidityState",
    "ValidityState.customError",
    "ValidityState.valid",
    ...[
      "validationMessage",
      "validity",
      "willValidate",
      "checkValidity()",
      "reportValidity()",
      "setCustomValidity(error)"
    ].map((n) => `${controls}.${n}`)
  ],
  input +
    `
 el.setCustomValidity("fix it");const bad=el.willValidate && el.validity.customError && !el.validity.valid && el.validationMessage==="fix it" && !el.checkValidity() && !el.reportValidity();
 el.setCustomValidity("");el.disabled=true; print(bad && !el.willValidate && el.validity.valid && el.validationMessage==="" && el.checkValidity());`
);
check(
  [
    "HTMLFormElement.checkValidity()",
    "HTMLFormElement.reportValidity()",
    "HTMLFormElement.reset()",
    "HTMLInputElement.value",
    "event/HTMLElement.invalid",
    "event/HTMLElement.reset"
  ],
  `const form=document.createElement("form");form.innerHTML="<input required value=orig>";const el=form.firstChild;
 let events="";el.oninvalid=()=>{events+="i";};form.onreset=()=>{events+="r";};el.value="";
 const failed=!form.checkValidity() && !form.reportValidity();form.reset();print(failed && el.value==="orig" && events==="iir" && form.checkValidity());`
);
check(
  ["HTMLFormElement.requestSubmit(submitter)", "event/HTMLElement.submit"],
  `const form=document.createElement("form");form.innerHTML="<button></button>";document.body.append(form);let seen=false;form.onsubmit=e=>{e.preventDefault();seen=e.submitter===form.firstChild;};form.requestSubmit(form.firstChild);print(seen);`
);
check(
  [
    "HTMLInputElement.stepUp(n)",
    "HTMLInputElement.stepDown(n)",
    "HTMLInputElement.valueAsNumber",
    "HTMLInputElement.type"
  ],
  input +
    `el.type="number";el.step="2";el.valueAsNumber=4;el.stepUp(3);const up=el.valueAsNumber===10;el.stepDown(2);print(up && el.value==="6" && el.type==="number");`
);
check(
  [
    "HTMLInputElement.checked",
    "HTMLInputElement.indeterminate",
    "HTMLElement.click()",
    "event/HTMLElement.change"
  ],
  input +
    `el.type="checkbox";document.body.append(el);el.indeterminate=true;let changes=0;let observed=false;
 el.onclick=e=>{observed=el.checked && !el.indeterminate;e.preventDefault();};el.click();
 const restored=observed && !el.checked && el.matches(":indeterminate");el.onclick=null;el.onchange=()=>{changes++;};el.click();print(restored && el.checked && !el.indeterminate && changes===1);`
);
check(
  [
    "HTMLTextAreaElement.value",
    "HTMLTextAreaElement.defaultValue",
    "HTMLTextAreaElement.textLength",
    "HTMLTextAreaElement.type"
  ],
  `const el=document.createElement("textarea");el.defaultValue="before";el.value="a🙂";el.defaultValue="after";print(el.value==="a🙂" && el.textLength===3 && el.type==="textarea" && el.textContent==="after");`
);
check(
  [
    "HTMLMeterElement.min",
    "HTMLMeterElement.max",
    "HTMLMeterElement.low",
    "HTMLMeterElement.high",
    "HTMLMeterElement.optimum",
    "HTMLMeterElement.value"
  ],
  `const m=document.createElement("meter");m.min=2;m.max=8;m.low=3;m.high=6;m.optimum=10;m.value=9;print(m.min===2 && m.max===8 && m.low===3 && m.high===6 && m.optimum===8 && m.value===8);`
);
check(
  ["HTMLProgressElement.position", "HTMLProgressElement.value"],
  `const p=document.createElement("progress");const initial=p.position===-1;p.max=8;p.value=2;print(initial && p.value===2 && p.position===0.25);`
);
const form = `const form=document.createElement("form");`;
check(
  [
    "HTMLFormElement.elements",
    "HTMLFormElement.length",
    "interface/HTMLFormControlsCollection",
    "HTMLFormControlsCollection.namedItem(name)",
    `${controls}.form`,
    "HTMLLabelElement.control",
    "HTMLLabelElement.form",
    "HTMLFieldSetElement.elements"
  ],
  form +
    `
 const list=form.elements;form.innerHTML="<fieldset><label><input name=field></label></fieldset>";
 const group=form.firstChild;const label=group.firstChild;const field=label.firstChild;
 print(field.form===form && label.form===form && label.control===field && list.namedItem("field")===field && list.length===2 && form.length===2 && group.elements[0]===field);`
);
check(
  [
    "HTMLSelectElement.options",
    "HTMLSelectElement.selectedIndex",
    "HTMLSelectElement.selectedOptions",
    "HTMLSelectElement.value",
    "HTMLSelectElement.type",
    "HTMLSelectElement.length",
    "interface/HTMLOptionsCollection",
    "HTMLOptionsCollection.length",
    "HTMLOptionsCollection.selectedIndex",
    "HTMLOptionElement.selected",
    "HTMLOptionElement.index",
    "HTMLOptionElement.form"
  ],
  form +
    `
 form.innerHTML="<select><option>a<option>b</select>";const el=form.firstChild;const list=el.options;const selected=el.selectedOptions;
 el.value="b";const last=list[1];const changed=selected[0]===last && last.selected && last.index===1 && last.form===form && el.selectedIndex===1 && list.selectedIndex===1;
 el.length=1;print(changed && el.type==="select-one" && list.length===1 && el.length===1 && el.value==="a");`
);
check(
  [
    "constructor/HTMLOptionElement.Option(text, value, defaultSelected, selected)",
    "HTMLOptionElement.text",
    "HTMLOptionElement.label",
    "HTMLOptionElement.value"
  ],
  `const o=new Option("  a  b  ","id",true,false);print(o.text==="a b" && o.label==="a b" && o.value==="id" && o.defaultSelected && !o.selected);`
);
for (const [owner, target] of [
  ["HTMLSelectElement", "el"],
  ["HTMLOptionsCollection", "el.options"]
]) {
  check(
    [
      `${owner}.add(element, before)`,
      owner === "HTMLSelectElement"
        ? "HTMLSelectElement.remove()"
        : "HTMLOptionsCollection.remove(index)"
    ],
    `const el=document.createElement("select");const target=${target};
 const a=new Option("a");const b=new Option("b");target.add(b);target.add(a,b);const ordered=el.firstChild===a && a.nextSibling===b;target.remove(0);document.body.append(el);el.remove();print(el.parentNode===null && ordered && el.firstChild===b && el.length===1);`
  );
}
check(
  ["HTMLSelectElement.item(index)", "HTMLSelectElement.namedItem(name)"],
  `const el=document.createElement("select");el.innerHTML="<option id=a>A<option id=b>B";print(el.item(1)===el.lastChild && el.namedItem("a")===el.firstChild && el.item(2)===null);`
);
check(
  ["HTMLDataListElement.options", "HTMLInputElement.list"],
  `const host=document.createElement("div");host.innerHTML="<input list=items><datalist id=items><option>A</option></datalist>";document.body.append(host);const list=host.lastChild;print(host.firstChild.list===list && list.options[0]===list.firstChild);`
);
check(
  ["HTMLOutputElement.defaultValue", "HTMLOutputElement.value"],
  `const out=document.createElement("output");out.defaultValue="a";out.value="b";print(out.defaultValue==="a" && out.textContent==="b" && out.value==="b");`
);
verify(
  ["HTMLInputElement.valueAsDate"],
  `const a=document.createElement('input');a.type='date';a.value='2024-02-29';const day=a.valueAsDate;const ok=day instanceof Date && day.toISOString()==='2024-02-29T00:00:00.000Z' && day!==a.valueAsDate;a.type='time';a.value='23:05:07.006';const time=a.valueAsDate.getTime()===83107006;a.type='week';a.valueAsDate=new Date('2021-01-01T12:00:00Z');const week=a.value==='2020-W53' && a.valueAsDate.toISOString()==='2020-12-28T00:00:00.000Z';a.type='month';a.valueAsDate=day;const month=a.value==='2024-02' && a.valueAsDate.getUTCDate()===1;a.valueAsDate=null;print(ok && time && week && month && a.value==='' && a.valueAsDate===null);`
);
verify(
  ["HTMLFormElement.submit()"],
  `const d=document.createElement('dialog');const f=document.createElement('form');f.method='dialog';d.append(f);document.body.append(d);let events=0;f.onsubmit=e=>{events++;};d.showModal();f.submit();print(events===0 && !d.open);`
);
verify(
  ["HTMLInputElement.showPicker()", "HTMLSelectElement.showPicker()"],
  `print(['input','select'].every(tag=>{const a=document.createElement(tag);a.disabled=true;try{a.showPicker();}catch(e){return e instanceof DOMException && e.name==='InvalidStateError';}return false;}));`
);
