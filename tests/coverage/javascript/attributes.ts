import type { Probes } from "../typescript/probes.ts";

// Check both directions of reflection. Expando properties cannot satisfy the
// tests because the corresponding attribute must also change and disappear.
export function attributes(p: Probes) {
  const cases: [string, string, string, string?, string?][] = [
    ["Anchor", "a", "name charset coords rev shape"],
    ["Area", "area", "", "noHref"],
    ["Body", "body", "aLink bgColor link text vLink"],
    ["BR", "br", "clear"],
    ["Canvas", "canvas", "", "", "height width"],
    ["Directory", "dir", "", "compact"],
    ["Div", "div", "align"],
    ["DList", "dl", "", "compact"],
    ["Embed", "embed", "align name"],
    ["Font", "font", "color face size"],
    ["Form", "form", "rel"],
    [
      "Frame",
      "frame",
      "frameBorder marginHeight marginWidth name scrolling",
      "noResize"
    ],
    ["FrameSet", "frameset", "cols rows"],
    ["Heading", "h2", "align"],
    ["HR", "hr", "align color size width", "noShade"],
    ["Html", "html", "version"],
    ["IFrame", "iframe", "align frameBorder marginHeight marginWidth scrolling"],
    ["Image", "img", "align border name", "", "height width hspace vspace"],
    ["Input", "input", "align useMap", "webkitdirectory", "maxLength minLength size"],
    ["Legend", "legend", "align"],
    ["LI", "li", "type", "", "value"],
    ["Link", "link", "charset rev target"],
    [
      "Marquee",
      "marquee",
      "behavior bgColor direction height width",
      "trueSpeed",
      "hspace vspace scrollAmount scrollDelay"
    ],
    ["Menu", "menu", "", "compact"],
    ["Meta", "meta", "scheme"],
    [
      "Object",
      "object",
      "align archive border code codeType standby useMap",
      "declare",
      "hspace vspace"
    ],
    ["OList", "ol", "", "compact", "start"],
    ["Paragraph", "p", "align"],
    ["Param", "param", "name type value valueType"],
    ["Pre", "pre", "", "", "width"],
    ["Script", "script", "charset event htmlFor"],
    ["Select", "select", "", "", "size"],
    ["Source", "source", "", "", "height width"],
    ["Style", "style", "type"],
    ["TableCaption", "caption", "align"],
    [
      "TableCell",
      "td",
      "align axis bgColor ch chOff height vAlign width",
      "noWrap",
      "colSpan rowSpan"
    ],
    ["TableCol", "col", "align ch chOff vAlign width", "", "span"],
    [
      "Table",
      "table",
      "align bgColor border cellPadding cellSpacing frame rules summary width"
    ],
    ["TableRow", "tr", "align bgColor ch chOff vAlign"],
    ["TableSection", "tbody", "align ch chOff vAlign"],
    ["TextArea", "textarea", "", "", "cols rows minLength maxLength"],
    ["UList", "ul", "type", "compact"],
    ["Video", "video", "", "disablePictureInPicture", "height width"]
  ];
  const aliases: Record<string, string> = {
    ch: "char",
    chOff: "charoff",
    htmlFor: "for"
  };
  for (const [owner, tag, strings, flags = "", integers = ""] of cases) {
    for (const key of `${strings} ${flags} ${integers}`.trim().split(/\s+/)) {
      const attribute = aliases[key] ?? key.toLowerCase();
      const flag = flags.split(" ").includes(key);
      const integer = integers.split(" ").includes(key);
      const setValue = flag ? "true" : integer ? "13" : '"Ab 5"';
      const setAttribute = integer ? "27" : "Other";
      p.run(
        `HTML${owner}Element.${key}`,
        `const el=document.createElement("${tag}");
        print(el.${key});
        el.${key}=${setValue};print(el.getAttribute("${attribute}"),el.${key});
        el.setAttribute("${attribute}","${setAttribute}");print(el.${key});
        el.removeAttribute("${attribute}");print(el.${key});`,
        flag
          ? "false\n true\ntrue\nfalse"
          : integer
            ? undefined
            : "\nAb 5 Ab 5\nOther\n"
      );
      p.programs[p.programs.length - 1].browser = true;
    }
  }
}
