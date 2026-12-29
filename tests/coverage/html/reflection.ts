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

// Compatibility properties still exposed by the HTML DOM, including table
// properties whose spelling differs from their historical attribute names.
const alignment = ["align", "ch=char", "chOff=charoff", "vAlign"];
reflect("Table", [
  "align",
  "bgColor",
  "border",
  "cellPadding",
  "cellSpacing",
  "frame",
  "rules",
  "summary",
  "width"
]);
reflect("TableCaption", ["align"], [], "caption");
reflect(
  "TableCell",
  [...alignment, "axis", "bgColor", "height", "width"],
  ["noWrap"],
  "td"
);
reflect("TableCol", [...alignment, "width"], [], "col");
reflect("TableRow", [...alignment, "bgColor"], [], "tr");
reflect("TableSection", alignment, [], "tbody");
reflect("Body", ["aLink", "bgColor", "link", "text", "vLink"]);
reflect("BR", ["clear"]);
reflect("Directory", [], ["compact"], "dir");
reflect("Div", ["align"]);
reflect("DList", [], ["compact"], "dl");
reflect("Embed", ["align"]);
reflect("Font", ["color", "face", "size"]);
const frameLayout = ["frameBorder", "marginHeight", "marginWidth", "scrolling"];
reflect("Frame", [...frameLayout, "name"], ["noResize"]);
reflect("FrameSet", ["cols", "rows"]);
reflect("Heading", ["align"], [], "h2");
reflect("HR", ["align", "color", "size", "width"], ["noShade"]);
reflect("Html", ["version"]);
reflect("IFrame", [...frameLayout, "align"]);
reflect("Image", ["align", "border"], [], "img");
reflect("Input", ["align"]);
reflect("Legend", ["align"]);
reflect("LI", ["type"]);
reflect(
  "Marquee",
  ["behavior", "bgColor", "direction", "height", "width"],
  ["trueSpeed"]
);
reflect("Menu", [], ["compact"]);
reflect(
  "Object",
  ["align", "archive", "border", "code", "codeType", "standby"],
  ["declare"]
);
reflect("OList", [], ["compact"], "ol");
reflect("Paragraph", ["align"], [], "p");
reflect("Param", ["name", "type", "value", "valueType"]);
reflect("UList", ["type"], ["compact"], "ul");
