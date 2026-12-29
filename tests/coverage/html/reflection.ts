import { programs } from "./api.ts";

// Exercise both directions on a single live node. The parser cases in
// attributes.ts separately cover initial values from static markup.
function reflect(element: string, strings: string[], flags: string[] = []) {
  const tag = element.toLowerCase();
  for (const spec of [...strings, ...flags]) {
    const [property, attr = property.toLowerCase()] = spec.split("=");
    const member = `el.${property}`;
    const steps = flags.includes(spec)
      ? `el.setAttribute("${attr}", "false");
         const present = ${member} === true;
         ${member} = false;
         const removed = !el.hasAttribute("${attr}") && ${member} === false;
         ${member} = true;
         const written = el.getAttribute("${attr}") === "";
         el.removeAttribute("${attr}");
         print(present && removed && written && ${member} === false);`
      : `${member} = " A&B ";
         const written = el.getAttribute("${attr}") === " A&B ";
         el.setAttribute("${attr}", "second");
         const changed = ${member} === "second";
         el.removeAttribute("${attr}");
         print(written && changed && ${member} === "");`;
    programs.push({
      features: [`DOM attribute/HTML${element}Element.${property}`],
      body: `const el = document.createElement("${tag}");\n${steps}`,
      expected: "true"
    });
  }
}

reflect("Button", ["formTarget", "name", "value"], ["disabled", "formNoValidate"]);
reflect("FieldSet", ["name"], ["disabled"]);
reflect("Form", ["acceptCharset=accept-charset", "name", "target"], ["noValidate"]);
reflect(
  "Input",
  [
    "accept",
    "alt",
    "defaultValue=value",
    "dirName",
    "formTarget",
    "max",
    "min",
    "name",
    "pattern",
    "placeholder",
    "step",
    "useMap"
  ],
  [
    "defaultChecked=checked",
    "disabled",
    "formNoValidate",
    "multiple",
    "readOnly",
    "required"
  ]
);
reflect("Label", ["htmlFor=for"]);
reflect("OptGroup", ["label"], ["disabled"]);
reflect("Option", [], ["defaultSelected=selected", "disabled"]);
reflect("Output", ["name"]);
reflect("Select", ["name"], ["disabled", "multiple", "required"]);
reflect(
  "TextArea",
  ["dirName", "name", "placeholder", "wrap"],
  ["disabled", "readOnly", "required"]
);
