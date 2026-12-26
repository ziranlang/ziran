import type { Probes } from "./probes.ts";

// Concrete tag-to-interface pairs from lib.dom. Verify each namespace, local
// name and interface against the browser, including inherited prototypes.
export function elementCases(p: Probes) {
  function example(name: string, body: string) {
    p.run(name, body);
    p.programs[p.programs.length - 1].browser = true;
  }
  const checked = new Set<string>();
  function tags(map: string, namespace: string, groups: Record<string, string>) {
    for (const [type, names] of Object.entries(groups)) {
      const members = names.split(" ");
      for (const tag of members) {
        const create = namespace
          ? `document.createElementNS("${namespace}","${tag}")`
          : `document.createElement("${tag}")`;
        const setup = `const e=${create};`;
        example(
          `${map}.${tag}`,
          setup + `print(e.localName,e.namespaceURI,e instanceof ${type});`
        );
        if (!checked.has(type)) {
          checked.add(type);
          example(
            type,
            setup +
              `print(e instanceof ${type},e.constructor===${type},document.createTextNode("x") instanceof ${type});`
          );
          const listen =
            setup +
            `let hits=0;
            const listener=(event:Event)=>{hits++;print(event.type,event.target===e,event.currentTarget===e);};
            e.addEventListener("click",listener);`;
          const send = `e.dispatchEvent(new MouseEvent("click"));print(hits);`;
          example(
            `${type}.addEventListener`,
            listen + `e.addEventListener("click",listener);` + send
          );
          example(
            `${type}.removeEventListener`,
            listen + send + `e.removeEventListener("click",listener);` + send
          );

          example(
            `${type}.prototype`,
            setup + `print(Object.getPrototypeOf(e)===${type}.prototype);`
          );
        }
      }
    }
  }
  tags("HTMLElementTagNameMap", "", {
    HTMLAnchorElement: "a",
    HTMLElement:
      "abbr address article aside b bdi bdo cite code dd dfn dt em figcaption figure footer header hgroup i kbd main mark nav noscript rp rt ruby s samp search section small strong sub summary sup u var wbr",
    HTMLAreaElement: "area",
    HTMLAudioElement: "audio",
    HTMLBaseElement: "base",
    HTMLQuoteElement: "blockquote q",
    HTMLBodyElement: "body",
    HTMLBRElement: "br",
    HTMLButtonElement: "button",
    HTMLCanvasElement: "canvas",
    HTMLTableCaptionElement: "caption",
    HTMLTableColElement: "col colgroup",
    HTMLDataElement: "data",
    HTMLDataListElement: "datalist",
    HTMLModElement: "del ins",
    HTMLDetailsElement: "details",
    HTMLDialogElement: "dialog",
    HTMLDivElement: "div",
    HTMLDListElement: "dl",
    HTMLEmbedElement: "embed",
    HTMLFieldSetElement: "fieldset",
    HTMLFormElement: "form",
    HTMLHeadingElement: "h1 h2 h3 h4 h5 h6",
    HTMLHeadElement: "head",
    HTMLHRElement: "hr",
    HTMLHtmlElement: "html",
    HTMLIFrameElement: "iframe",
    HTMLImageElement: "img",
    HTMLInputElement: "input",
    HTMLLabelElement: "label",
    HTMLLegendElement: "legend",
    HTMLLIElement: "li",
    HTMLLinkElement: "link",
    HTMLMapElement: "map",
    HTMLMenuElement: "menu",
    HTMLMetaElement: "meta",
    HTMLMeterElement: "meter",
    HTMLObjectElement: "object",
    HTMLOListElement: "ol",
    HTMLOptGroupElement: "optgroup",
    HTMLOptionElement: "option",
    HTMLOutputElement: "output",
    HTMLParagraphElement: "p",
    HTMLPictureElement: "picture",
    HTMLPreElement: "pre",
    HTMLProgressElement: "progress",
    HTMLScriptElement: "script",
    HTMLSelectElement: "select",
    HTMLSlotElement: "slot",
    HTMLSourceElement: "source",
    HTMLSpanElement: "span",
    HTMLStyleElement: "style",
    HTMLTableElement: "table",
    HTMLTableSectionElement: "tbody tfoot thead",
    HTMLTableCellElement: "td th",
    HTMLTemplateElement: "template",
    HTMLTextAreaElement: "textarea",
    HTMLTimeElement: "time",
    HTMLTitleElement: "title",
    HTMLTableRowElement: "tr",
    HTMLTrackElement: "track",
    HTMLUListElement: "ul",
    HTMLVideoElement: "video"
  });
  tags("HTMLElementDeprecatedTagNameMap", "", {
    HTMLElement:
      "acronym basefont big center menuitem nobr noembed noframes plaintext rb rtc strike tt",
    HTMLUnknownElement: "applet bgsound blink isindex keygen multicol nextid spacer",
    HTMLDirectoryElement: "dir",
    HTMLFontElement: "font",
    HTMLFrameElement: "frame",
    HTMLFrameSetElement: "frameset",
    HTMLPreElement: "listing xmp",
    HTMLMarqueeElement: "marquee",
    HTMLParamElement: "param"
  });
  tags("MathMLElementTagNameMap", "http://www.w3.org/1998/Math/MathML", {
    MathMLElement:
      "a annotation annotation-xml maction math merror mfrac mi mmultiscripts mn mo mover mpadded mphantom mprescripts mroot mrow ms mspace msqrt mstyle msub msubsup msup mtable mtd mtext mtr munder munderover semantics"
  });
  tags("SVGElementTagNameMap", "http://www.w3.org/2000/svg", {
    SVGAElement: "a",
    SVGAnimateElement: "animate",
    SVGAnimateMotionElement: "animateMotion",
    SVGAnimateTransformElement: "animateTransform",
    SVGCircleElement: "circle",
    SVGClipPathElement: "clipPath",
    SVGDefsElement: "defs",
    SVGDescElement: "desc",
    SVGEllipseElement: "ellipse",
    SVGFEBlendElement: "feBlend",
    SVGFEColorMatrixElement: "feColorMatrix",
    SVGFEComponentTransferElement: "feComponentTransfer",
    SVGFECompositeElement: "feComposite",
    SVGFEConvolveMatrixElement: "feConvolveMatrix",
    SVGFEDiffuseLightingElement: "feDiffuseLighting",
    SVGFEDisplacementMapElement: "feDisplacementMap",
    SVGFEDistantLightElement: "feDistantLight",
    SVGFEDropShadowElement: "feDropShadow",
    SVGFEFloodElement: "feFlood",
    SVGFEFuncAElement: "feFuncA",
    SVGFEFuncBElement: "feFuncB",
    SVGFEFuncGElement: "feFuncG",
    SVGFEFuncRElement: "feFuncR",
    SVGFEGaussianBlurElement: "feGaussianBlur",
    SVGFEImageElement: "feImage",
    SVGFEMergeElement: "feMerge",
    SVGFEMergeNodeElement: "feMergeNode",
    SVGFEMorphologyElement: "feMorphology",
    SVGFEOffsetElement: "feOffset",
    SVGFEPointLightElement: "fePointLight",
    SVGFESpecularLightingElement: "feSpecularLighting",
    SVGFESpotLightElement: "feSpotLight",
    SVGFETileElement: "feTile",
    SVGFETurbulenceElement: "feTurbulence",
    SVGFilterElement: "filter",
    SVGForeignObjectElement: "foreignObject",
    SVGGElement: "g",
    SVGImageElement: "image",
    SVGLineElement: "line",
    SVGLinearGradientElement: "linearGradient",
    SVGMarkerElement: "marker",
    SVGMaskElement: "mask",
    SVGMetadataElement: "metadata",
    SVGMPathElement: "mpath",
    SVGPathElement: "path",
    SVGPatternElement: "pattern",
    SVGPolygonElement: "polygon",
    SVGPolylineElement: "polyline",
    SVGRadialGradientElement: "radialGradient",
    SVGRectElement: "rect",
    SVGScriptElement: "script",
    SVGSetElement: "set",
    SVGStopElement: "stop",
    SVGStyleElement: "style",
    SVGSVGElement: "svg",
    SVGSwitchElement: "switch",
    SVGSymbolElement: "symbol",
    SVGTextElement: "text",
    SVGTextPathElement: "textPath",
    SVGTitleElement: "title",
    SVGTSpanElement: "tspan",
    SVGUseElement: "use",
    SVGViewElement: "view"
  });
}
