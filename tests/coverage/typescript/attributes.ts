import type { Probes } from "./probes.ts";

// Exercise both directions independently. An expando can retain writes but
// cannot track changes to the content attribute or its removal.
export function attributeValues(p: Probes) {
  const cases: [string, string, string, string?][] = [
    ["HTMLElement", "div", "accessKey lang title", "inert"],
    ["HTMLAnchorElement", "a", "download ping hreflang rel target type"],
    ["HTMLAreaElement", "area", "download ping rel target alt coords shape"],
    ["HTMLBaseElement", "base", "target"],
    ["HTMLButtonElement", "button", "formTarget name value", "disabled formNoValidate"],
    ["HTMLDataElement", "data", "value"],
    ["HTMLDetailsElement", "details", "name", "open"],
    ["HTMLDialogElement", "dialog", "", "open"],
    ["HTMLEmbedElement", "embed", "height width type"],
    ["HTMLFieldSetElement", "fieldset", "name", "disabled"],
    ["HTMLFormElement", "form", "name target acceptCharset", "noValidate"],
    [
      "HTMLIFrameElement",
      "iframe",
      "name height width allow srcdoc",
      "allowFullscreen"
    ],
    ["HTMLImageElement", "img", "alt sizes srcset useMap", "isMap"],
    [
      "HTMLInputElement",
      "input",
      "name alt formTarget accept dirName defaultValue max min pattern placeholder step",
      "defaultChecked disabled formNoValidate multiple readOnly required"
    ],
    ["HTMLLabelElement", "label", "htmlFor"],
    [
      "HTMLLinkElement",
      "link",
      "hreflang rel type imageSizes imageSrcset integrity media"
    ],
    ["HTMLMapElement", "map", "name"],
    ["HTMLMediaElement", "video", "", "autoplay controls loop defaultMuted"],
    ["HTMLMetaElement", "meta", "name content httpEquiv media"],
    ["HTMLModElement", "del", "dateTime"],
    ["HTMLObjectElement", "object", "name height width type"],
    ["HTMLOListElement", "ol", "type", "reversed"],
    ["HTMLOptGroupElement", "optgroup", "label", "disabled"],
    ["HTMLOptionElement", "option", "", "disabled defaultSelected"],
    ["HTMLOutputElement", "output", "name"],
    ["HTMLScriptElement", "script", "type integrity", "defer noModule"],
    ["HTMLSelectElement", "select", "name", "disabled multiple required"],
    ["HTMLSlotElement", "slot", "name"],
    ["HTMLSourceElement", "source", "type sizes srcset media"],
    ["HTMLStyleElement", "style", "media"],
    ["HTMLTableCellElement", "th", "headers abbr"],
    [
      "HTMLTemplateElement",
      "template",
      "",
      "shadowRootClonable shadowRootDelegatesFocus shadowRootSerializable"
    ],
    [
      "HTMLTextAreaElement",
      "textarea",
      "name dirName placeholder wrap",
      "disabled readOnly required"
    ],
    ["HTMLTimeElement", "time", "dateTime"],
    ["HTMLTrackElement", "track", "label srclang", "default"],
    ["HTMLVideoElement", "video", "", "playsInline"]
  ];
  const names: Record<string, string> = {
    acceptCharset: "accept-charset",
    httpEquiv: "http-equiv",
    htmlFor: "for",
    defaultMuted: "muted",
    defaultValue: "value",
    defaultChecked: "checked",
    defaultSelected: "selected"
  };
  for (const [owner, tag, strings, flags = ""] of cases) {
    for (const key of `${strings} ${flags}`.trim().split(/\s+/)) {
      const flag = flags.split(" ").includes(key);
      const attr = names[key] ?? key.toLowerCase();
      p.run(
        `${owner}.${key}`,
        `const e=document.createElement("${tag}");
        print(e.${key});e.${key}=${flag ? "true" : '"one"'};
        print(e.${key},e.getAttribute("${attr}"));
        e.setAttribute("${attr}","two");print(e.${key});
        e.removeAttribute("${attr}");print(e.${key});`
      );
      p.programs[p.programs.length - 1].browser = true;
    }
  }
}
