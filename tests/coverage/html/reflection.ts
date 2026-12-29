import { programs } from "./api.ts";

// Exercise both directions on a single live node. The parser cases in
// attributes.ts separately cover initial values from static markup.
function reflect(
  element: string,
  strings: string[],
  flags: string[] = [],
  tag = element.toLowerCase()
) {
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
reflect(
  "Form",
  ["acceptCharset=accept-charset", "name", "rel", "target"],
  ["noValidate"]
);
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

// Interface names can differ from the element used to exercise the property.
reflect("", ["accessKey", "lang", "title"], ["inert"], "div");
reflect(
  "Anchor",
  ["charset", "coords", "download", "name", "ping", "rel", "rev", "shape"],
  [],
  "a"
);
reflect("Area", ["alt", "coords", "download", "ping", "rel", "shape"], ["noHref"]);
reflect("Base", ["target"]);
reflect("Data", ["value"]);
reflect("Details", ["name"], ["open"]);
reflect("Dialog", [], ["open"]);
reflect("Embed", ["height", "name", "type", "width"]);
reflect("IFrame", ["allow", "height", "name", "srcdoc", "width"], ["allowFullscreen"]);
reflect("Image", ["alt", "name", "sizes", "srcset", "useMap"], ["isMap"], "img");
reflect("Link", [
  "charset",
  "hreflang",
  "imageSizes",
  "imageSrcset",
  "integrity",
  "media",
  "rel",
  "rev",
  "target",
  "type"
]);
reflect("Map", ["name"]);
reflect("Media", [], ["autoplay", "controls", "loop", "defaultMuted=muted"], "audio");
reflect("Meta", ["content", "httpEquiv=http-equiv", "media", "name", "scheme"]);
reflect("Mod", ["dateTime"], [], "ins");
reflect("Object", ["height", "name", "type", "useMap", "width"]);
reflect("OList", ["type"], ["reversed"], "ol");
reflect(
  "Script",
  ["charset", "event", "htmlFor=for", "integrity", "type"],
  ["async", "defer", "noModule"]
);
reflect("Slot", ["name"]);
reflect("Source", ["media", "sizes", "srcset", "type"]);
reflect("Style", ["media", "type"]);
reflect("TableCell", ["abbr"], [], "th");
reflect(
  "Template",
  [],
  ["shadowRootClonable", "shadowRootDelegatesFocus", "shadowRootSerializable"]
);
reflect("Time", ["dateTime"]);
reflect("Track", ["label", "srclang"], ["default"]);
reflect("Video", [], ["playsInline"]);
