import { api } from "./api.ts";

const attr = api("attributes");
attr.element(
  "HTML_elements/style",
  "<span style='color:red;color:blue'>",
  "el.style.color",
  "blue"
);
for (const tag of ["input", "button"]) {
  attr.element(
    `${tag}/popovertarget`,
    `<${tag} type=button popovertarget=p></${tag}><div id=p popover></div>`,
    "el.popoverTargetElement === host.lastElementChild",
    true
  );
}
attr.element("input/list", "<input list=d><datalist id=d>", "el.list.id", "d");
attr.element(
  "iframe/sandbox",
  "<iframe sandbox='allow-forms allow-forms'></iframe>",
  "el.sandbox.length",
  1
);
attr.element("output/for", "<output for='a b a'>", "el.htmlFor.length", 2);
attr.element(
  "link/sizes",
  "<link rel=icon sizes='any 32x32 any'>",
  "el.sizes.item(1)",
  "32x32"
);
for (const tag of ["script", "link", "style"]) {
  attr.element(
    `${tag}/blocking`,
    `<${tag} blocking='render render'>`,
    "el.blocking.length",
    1
  );
}
attr.element(
  "HTML_elements/is",
  "<button is=x-action></button>",
  "el instanceof Action",
  true,
  `class Action extends HTMLButtonElement {}
customElements.define("x-action", Action, {extends:"button"});`
);

const custom = api("custom-elements");
const face = `class Field extends HTMLElement {
  static formAssociated = true;
  constructor() { super(); this.internals = this.attachInternals(); }
  formDisabledCallback(disabled) { this.blocked = disabled; }
}
customElements.define("x-field", Field);`;
for (const [key, expression, expected] of [
  ["disabled", "el.firstElementChild.blocked", true],
  ["form", "el.firstElementChild.internals.form.id", "f"],
  ["name", "new FormData(el).get('n')", "answer"],
  ["readonly", "el.firstElementChild.internals.willValidate", false]
] as const) {
  attr.element(
    `form-associated_custom_elements/${key}`,
    `<form id=f><x-field name=n ${key === "form" ? "form=f" : key === "name" ? "" : key}></x-field></form>`,
    expression,
    expected,
    face + `\nhost.querySelector('x-field').internals.setFormValue('answer');`
  );
}
custom.element(
  "custom-elements custom-elements-intro custom-elements-autonomous-example",
  "<x-count></x-count>",
  "el.textContent",
  "one",
  `customElements.define('x-count',class extends HTMLElement { connectedCallback(){this.textContent='one';} });`
);
custom.check(
  "custom-elements-api custom-elements-core-concepts",
  "customElements.get('x-note') === Note",
  true,
  "class Note extends HTMLElement {} customElements.define('x-note',Note);"
);
custom.check(
  "custom-element-conformance",
  "errorName",
  "SyntaxError",
  `let errorName=''; try{ customElements.define('invalid',class extends HTMLElement {}); } catch(e){if(e&&typeof e==='object'&&'name'in e)errorName=String(e.name);}`
);
custom.check(
  "upgrades custom-elements-upgrades-examples",
  "el instanceof Item",
  true,
  `const el=document.createElement('x-item'); class Item extends HTMLElement {} customElements.define('x-item',Item); customElements.upgrade(el);`
);
custom.element(
  "custom-element-reactions",
  "<x-watch a=one></x-watch>",
  "log",
  "onetwo",
  `let log=''; customElements.define('x-watch',class extends HTMLElement {static observedAttributes=['a']; attributeChangedCallback(k,old,value){log+=value;}}); el.setAttribute('a','two');`
);
custom.element(
  "custom-elements-autonomous-drawbacks",
  "<x-button></x-button>",
  "el.tabIndex",
  -1,
  "customElements.define('x-button',class extends HTMLElement {});"
);
custom.element(
  "custom-elements-customized-builtin-example",
  "<button is=x-button disabled></button>",
  "el instanceof Button && el.disabled",
  true,
  `class Button extends HTMLButtonElement {} customElements.define('x-button',Button,{extends:'button'});`
);
custom.element(
  "custom-elements-face-example form-associated-custom-elements",
  "<form><x-field name=answer></x-field></form>",
  "new FormData(el).get('answer')",
  42,
  face + `el.firstChild.internals.setFormValue('42');`
);
custom.element(
  "custom-state-pseudo-class exposing-custom-element-states",
  "<x-field></x-field>",
  "el.matches(':state(busy)')",
  true,
  face + `el.internals.states.add('busy');`
);
custom.element(
  "accessibility-semantics custom-elements-accessibility-example",
  "<x-field></x-field>",
  "el.internals.role",
  "slider",
  face + `el.internals.role='slider';`
);
custom.element(
  "element-internals the-elementinternals-interface",
  "<x-field></x-field>",
  "el.internals.validationMessage",
  "invalid",
  face + `el.internals.setValidity({customError:true},'invalid');`
);
custom.element(
  "shadow-root-access",
  "<x-field></x-field>",
  "el.internals.shadowRoot === root",
  true,
  face + `const root=el.attachShadow({mode:'closed'});`
);
custom.element(
  "scoped-custom-element-registries the-customelementregistry-attribute",
  "<div customelementregistry><x-box></x-box></div>",
  "el.firstChild.customElementRegistry === registry",
  true,
  `const registry=new CustomElementRegistry(); registry.initialize(el);`
);
custom.element(
  "preserving-custom-element-state-when-moved",
  "<x-row></x-row><b></b>",
  "moves",
  1,
  `let moves=0; customElements.define('x-row',class extends HTMLElement {connectedMoveCallback(){moves++;}});host.moveBefore(el,null);`
);

const lists = api("common-dom-interfaces");
lists.element(
  "collections the-htmlformcontrolscollection-interface",
  "<form><input name=a><input name=a></form>",
  "el.elements.namedItem('a').length",
  2
);
lists.element(
  "the-htmloptionscollection-interface",
  "<select><option>A<option>B</select>",
  "el.options[0].text",
  "B",
  "el.options.remove(0);"
);
lists.element(
  "the-htmlallcollection-interface",
  "<i id=all-item></i>",
  "document.all.namedItem('all-item') === el",
  true
);
lists.check(
  "the-domstringlist-interface",
  "location.ancestorOrigins.item(location.ancestorOrigins.length) === null",
  true
);
const micro = api("common-microsyntaxes");
for (const [anchor, type, value, expected] of [
  ["dates dates-and-times", "date", "2023-02-29", ""],
  ["months", "month", "2024-13", ""],
  ["weeks", "week", "2021-W53", ""],
  ["times", "time", "24:00", ""],
  [
    "local-dates-and-times",
    "datetime-local",
    "2024-02-29 10:05:00",
    "2024-02-29T10:05"
  ],
  ["colours", "color", "#AaBbCc", "#aabbcc"],
  ["floating-point-numbers", "number", "1e+2", "1e+2"],
  ["comma-separated-tokens", "email", " a@b.co , c@d.co ", "a@b.co,c@d.co"]
]) {
  micro.element(
    anchor,
    `<input type=${type} multiple value='${value}'>`,
    "el.value",
    expected
  );
}
micro.element(
  "space-separated-tokens unique-values",
  "<b class='one  two one'>",
  "el.classList.length",
  2
);
micro.check("mq syntax-references", "matchMedia('(min-width: 0px)').matches", true);
micro.element(
  "percentages-and-dimensions nonzero-percentages-and-lengths",
  "<div style='width:120px'><table width='50%'></table></div>",
  "el.firstChild.offsetWidth",
  60
);
const forms = api("forms");
forms.element(
  "forms introduction-4 writing-a-form's-user-interface the-label-element",
  "<label for=field>Name</label><input id=field>",
  "el.control === host.lastChild",
  true
);
forms.element(
  "the-form-element categories",
  "<form><input><button></button><img></form>",
  "el.elements.length",
  2
);
forms.element(
  "client-side-form-validation input-author-notes",
  "<form><input type=email value=invalid></form>",
  "el.checkValidity()",
  false
);
forms.element(
  "enabling-client-side-automatic-filling-of-form-controls the-difference-between-the-field-type,-the-autofill-field-name,-and-the-input-modality",
  "<input type=text autocomplete='SHIPPING POSTAL-CODE' inputmode=numeric>",
  "el.type+' '+el.autocomplete+' '+el.inputMode",
  "text shipping postal-code numeric"
);
forms.element(
  "implementing-the-server-side-processing-for-a-form",
  "<form><input name=k value=a><input name=k value=b></form>",
  "new URLSearchParams(new FormData(el)).getAll('k').join(',')",
  "a,b"
);
const form = api("form-control-infrastructure");
form.element(
  "a-form-control's-value resetting-a-form",
  "<form><input value=old></form>",
  "el.elements[0].value",
  "old",
  "el.elements[0].value='new';el.reset();"
);
form.element(
  "attributes-common-to-form-controls naming-form-controls:-the-name-attribute form-control-infrastructure",
  "<form><textarea name=q>Text</textarea></form>",
  "el.elements.namedItem('q').value",
  "Text"
);
form.element(
  "autofill autofill-processing-model autofilling-form-controls:-the-autocomplete-attribute",
  "<input autocomplete=' SECTION-A  SHIPPING  STREET-ADDRESS '>",
  "el.autocomplete",
  "section-a shipping street-address"
);
form.element(
  "constraint-validation constraints definitions introduction-5",
  "<input type=number min=4 value=3>",
  "el.validity.rangeUnderflow && !el.validity.valid",
  true
);
form.element(
  "the-constraint-validation-api",
  "<input>",
  "el.validationMessage",
  "required",
  "el.setCustomValidity('required');"
);
form.element(
  "security-forms mutability",
  "<input readonly required>",
  "el.willValidate",
  false
);
form.element(
  "constructing-form-data-set converting-an-entry-list-to-a-list-of-name-value-pairs url-encoded-form-data",
  "<form><input name=x value='a &amp; b'><input disabled name=y></form>",
  "new URLSearchParams(new FormData(el)).toString()",
  "x=a+%26+b"
);
form.element(
  "submitting-element-directionality:-the-dirname-attribute",
  "<form><input dir=rtl name=x dirname=direction></form>",
  "new FormData(el).get('direction')",
  "rtl"
);
form.element(
  "selecting-a-form-submission-encoding",
  "<form accept-charset=UTF-8><input type=hidden name=_charset_></form>",
  "new FormData(el).get('_charset_')",
  "UTF-8"
);
form.element(
  "the-formdataevent-interface",
  "<form></form>",
  "new FormData(el).get('added')",
  "yes",
  "el.onformdata=e=>e.formData.append('added','yes');"
);
form.element(
  "form-submission-2 form-submission-algorithm the-submitevent-interface",
  "<form><button id=send></button></form>",
  "submitted",
  "send",
  "let submitted=''; el.onsubmit=e=>{e.preventDefault();submitted=e.submitter.id;};el.requestSubmit(el.firstChild);"
);
form.element(
  "limiting-user-input-length:-the-maxlength-attribute",
  "<input maxlength=2 value=abcd>",
  "el.value",
  "abcd"
);
form.script(
  "multipart-form-data",
  `const data=new FormData();data.append('k','answer');new Response(data).text().then(body=>print(body.includes('name="k"\\r\\n\\r\\nanswer\\r\\n')));`,
  true
);
form.element(
  "plain-text-form-data",
  "<form enctype=text/plain><button formenctype=text/plain></button></form>",
  "el.firstChild.formEnctype",
  "text/plain"
);
api("form-elements").element(
  "the-meter-element",
  "<meter min=2 max=8 value=10>",
  "el.value",
  8
);
const input = api("input");
input.element(
  "states-of-the-type-attribute the-input-element",
  "<input type=unknown>",
  "el.type",
  "text"
);
input.element(
  "common-input-element-apis",
  "<input value=abc>",
  "el.value",
  "aZc",
  "el.value='abc';el.setSelectionRange(1,2);el.setRangeText('Z');"
);
input.element(
  "common-input-element-events",
  "<input type=checkbox>",
  "log",
  "input,change",
  "let log=''; el.oninput=()=>log+='input'; el.onchange=()=>log+=',change';el.click();"
);
input.element(
  "common-input-element-attributes the-pattern-attribute",
  "<input pattern='[0-9]+' value=123a>",
  "el.validity.patternMismatch",
  true
);
input.element(
  "the-list-attribute",
  "<input list=x><datalist id=x><option value=one></datalist>",
  "el.list.options[0].value",
  "one"
);
input.element(
  "the-min-and-max-attributes",
  "<input type=range min=4 max=9 value=20>",
  "el.valueAsNumber",
  9
);
input.element(
  "the-readonly-attribute",
  "<input readonly>",
  "el.matches(':read-only')",
  true
);
input.element(
  "the-required-attribute",
  "<input required>",
  "el.validity.valueMissing",
  true
);
input.element(
  "the-step-attribute input-impl-notes",
  "<input type=number min=0.1 step=0.2 value=0.3>",
  "el.value",
  "0.5",
  "el.stepUp();"
);
