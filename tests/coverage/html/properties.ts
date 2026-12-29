import { programs } from "./api.ts";

// Independent Chromium expectations. Read back through the other API after
// each change so a JS expando cannot satisfy an IDL reflection check.
const owners: Record<string, string> = {
  a: "Anchor",
  area: "Area",
  audio: "Media",
  blockquote: "Quote",
  button: "Button",
  div: "",
  img: "Image",
  ins: "Mod",
  iframe: "IFrame",
  li: "LI",
  ol: "OList",
  textarea: "TextArea"
};

function properties(
  tags: string,
  names: string,
  steps: (member: string, attr: string) => string
) {
  for (const tag of tags.split(" ")) {
    for (const name of names.split(" ")) {
      const owner = owners[tag] ?? tag[0].toUpperCase() + tag.slice(1);
      programs.push({
        features: [`DOM attribute/HTML${owner}Element.${name}`],
        body: `const el=document.createElement("${tag}");\n${steps(`el.${name}`, name.toLowerCase())}`,
        expected: "true"
      });
    }
  }
}

function url(tags: string, names: string) {
  properties(
    tags,
    names,
    (p, a) => `${p}="https://waozi.xyz/a/../b";
 const raw=el.getAttribute("${a}")==="https://waozi.xyz/a/../b";
 el.setAttribute("${a}","https://waozi.xyz/dir/../leaf?q=1#x");
 print(raw && ${p}==="https://waozi.xyz/leaf?q=1#x");`
  );
}

url("audio embed frame iframe img input script source track", "src");
url("base link", "href");
url("blockquote ins", "cite");
url("frame iframe img", "longDesc");
url("video", "poster");
url("object", "data codeBase");
properties(
  "body",
  "background",
  (p) =>
    `${p}="a/../b";const raw=el.getAttribute("background")==="a/../b";el.setAttribute("background","./bg");print(raw && ${p}==="./bg");`
);
url("img", "lowsrc");
url("form", "action");

function keyword(tags: string, name: string, valid: string, invalid: string) {
  properties(
    tags,
    name,
    (p, a) => `${p}="${valid.toUpperCase()}";
 const known=el.getAttribute("${a}")==="${valid.toUpperCase()}" && ${p}==="${valid}";
 el.setAttribute("${a}","unknown-keyword");print(known && ${p}==="${invalid}");`
  );
}

keyword("a area iframe img link script", "referrerPolicy", "no-referrer", "");
keyword("audio img link script", "crossOrigin", "use-credentials", "anonymous");
keyword("iframe img", "loading", "lazy", "auto");
keyword("img link script", "fetchPriority", "high", "auto");
keyword("img", "decoding", "async", "auto");
keyword("div", "dir", "rtl", "");
keyword("div", "popover", "auto", "manual");
keyword("form", "method", "post", "get");
keyword("form", "enctype", "text/plain", "application/x-www-form-urlencoded");
keyword("form", "autocomplete", "off", "on");
keyword("track", "kind", "captions", "metadata");
keyword("template", "shadowRootMode", "closed", "");
keyword("link", "as", "script", "");
keyword("dialog", "closedBy", "any", "none");

function number(tags: string, names: string) {
  properties(
    tags,
    names,
    (p, a) => `${p}=17;const written=el.getAttribute("${a}")==="17";
 el.setAttribute("${a}","023");print(written && ${p}===23);`
  );
}
// WHATWG obsolete.html#dom-embed-hspace and #dom-input-hspace require
// unsigned reflection in both axes. Chromium omits these four properties.
number("embed img input marquee object", "hspace vspace");
number("canvas img source video", "height width");
number("textarea", "cols rows");
number("input textarea", "minLength maxLength");
number("input select", "size");
number("ol", "start");
number("li", "value");
number("pre", "width");
number("marquee", "loop scrollAmount scrollDelay");
properties(
  "a area form link",
  "relList",
  (p) => `el.rel="next next prev";const tokens=${p};
 tokens.remove("next");tokens.add("help");
 print(tokens===${p} && el.rel==="prev help" && tokens.length===2);`
);
