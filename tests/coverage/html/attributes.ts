import type { MarkupCase } from "./markup.ts";

export const attributes: MarkupCase[] = [];
type Value = string | number | boolean | null | undefined;
type Example = [string | null, Value];

// Each group compares a sequence of independent elements, including an
// absent attribute. These are read-only DOM property expectations, so a
// present boolean is true even when its literal spelling is "false".
function read(
  tags: string,
  property: string,
  examples: Example[],
  attribute = property.toLowerCase(),
  section?: string
) {
  for (const tag of tags.split(" ")) {
    const element = tag === "*" ? "div" : tag;
    const context =
      (
        { th: "tr", td: "tr", col: "colgroup", colgroup: "table" } as Record<
          string,
          string
        >
      )[element] || "div";
    const close = /^(area|base|col|embed|img|input|link|meta|source|track)$/.test(
      element
    )
      ? ""
      : `</${element}>`;
    const feature = section
      ? `sections/${section}`
      : `attributes/${tag === "*" ? "HTML elements" : tag}/${attribute}`;
    attributes.push({
      id: section
        ? `reflection-${section.split("#")[1]}`
        : `reflection-${element}-${attribute}`,
      feature,
      context,
      property,
      input: examples
        .map(([value]) => {
          const declaration =
            value === null ? "" : ` ${attribute.toUpperCase()}="${value}"`;
          return `<${element}${declaration}>${close}`;
        })
        .join(""),
      expected: examples
        .map(([, value]) =>
          value == null ? `${value}\n` : `${typeof value} ${value}\n`
        )
        .join("")
    });
  }
}

function strings(tags: string, properties: string) {
  for (const spec of properties.split(" ")) {
    const [property, attribute] = spec.split("=");
    read(
      tags,
      property,
      [
        [null, ""],
        ["", ""],
        [" A&amp;B &#x1f4d6; ", " A&B 📖 "]
      ],
      attribute
    );
  }
}

strings("*", "accessKey className=class id lang slot title");
strings("a area", "download ping rel target");
strings("a link", "hreflang type");
strings("abbr dfn input link style", "title");
strings("area img input", "alt");
strings("area", "coords shape");
strings("base form", "target");
strings("button input", "formTarget");
strings(
  "button details fieldset form iframe input map meta object output select slot textarea",
  "name"
);
strings("button data", "value");
strings("del ins time", "dateTime");
strings("embed iframe object", "height width");
strings("embed object ol script source", "type");
strings("form", "acceptCharset=accept-charset");
strings("iframe", "allow srcdoc");
strings("img source", "sizes srcset");
strings("img", "useMap");
strings("input", "accept defaultValue=value max min pattern step");
strings("input textarea", "dirName placeholder");
strings("label", "htmlFor=for");
strings("link", "imageSizes imageSrcset rel");
strings("link script", "integrity");
strings("link meta source style", "media");
strings("meta", "content httpEquiv=http-equiv");
strings("optgroup track", "label");
strings("td th", "headers");
strings("textarea", "wrap");
strings("th", "abbr");
strings("track", "srclang");

function booleans(tags: string, properties: string) {
  for (const spec of properties.split(" ")) {
    const [property, attribute] = spec.split("=");
    read(
      tags,
      property,
      [
        [null, false],
        ["", true],
        ["false", true]
      ],
      attribute
    );
  }
}

booleans("*", "autofocus inert headingReset");
booleans("audio video", "autoplay controls loop defaultMuted=muted");
booleans("button fieldset input optgroup option select textarea", "disabled");
booleans("button input", "formNoValidate");
booleans("details dialog", "open");
booleans("form", "noValidate");
booleans("iframe", "allowFullscreen");
booleans("img", "isMap");
booleans("input", "alpha defaultChecked=checked");
booleans("input select", "multiple");
booleans("input textarea", "readOnly");
booleans("input select textarea", "required");
booleans("ol", "reversed");
booleans("option", "defaultSelected=selected");
booleans("script", "async defer noModule");
booleans(
  "template",
  "shadowRootClonable shadowRootDelegatesFocus shadowRootSerializable"
);
booleans("track", "default");
booleans("video", "playsInline");

function count(tags: string, property: string, missing: number, zero = 0) {
  read(tags, property, [
    [null, missing],
    ["", missing],
    ["0", zero],
    ["\t +0042.9", 42],
    ["-5", missing],
    ["2e5", 2]
  ]);
}

count("canvas", "height", 150);
count("canvas", "width", 300);
count("video source", "width", 0);
count("video source", "height", 0);
count("input textarea", "maxLength", -1);
count("input textarea", "minLength", -1);
count("input", "size", 20, 20);
count("select", "size", 0);
count("textarea", "cols", 20, 20);
count("textarea", "rows", 2, 2);
const columns: Example[] = [
  [null, 1],
  ["-2", 1],
  ["0", 1],
  ["1001", 1000],
  ["+17px", 17]
];
read("col colgroup", "span", columns);
read("td th", "colSpan", columns);
read("td th", "rowSpan", [
  [null, 1],
  ["0", 0],
  ["65535", 65534],
  ["-8", 1]
]);
read("li", "value", [
  [null, 0],
  ["-91", -91],
  ["  +14pt", 14],
  ["- 8", 0]
]);
read("ol", "start", [
  [null, 1],
  ["-9", -9],
  ["0", 0],
  [".2", 1]
]);

function keywords(
  tags: string,
  property: string,
  valid: string,
  missing: Value,
  invalid: Value = missing,
  empty: Value = invalid
) {
  read(tags, property, [
    [null, missing],
    [valid.toUpperCase(), valid],
    [valid + " ", invalid],
    ["", empty],
    ["unknown", invalid]
  ]);
}

keywords("* bdo", "dir", "rtl", "");
keywords("*", "contentEditable", "plaintext-only", "inherit", "inherit", "true");
keywords("*", "enterKeyHint", "search", "");
keywords("*", "inputMode", "decimal", "");
keywords("*", "popover", "hint", null, "manual", "auto");
keywords("a area iframe img link script", "referrerPolicy", "strict-origin", "");
keywords(
  "audio img link script video",
  "crossOrigin",
  "use-credentials",
  null,
  "anonymous"
);
keywords("audio iframe img video", "loading", "lazy", "eager");
keywords("button input", "formMethod", "post", "", "get");
keywords(
  "button input",
  "formEnctype",
  "text/plain",
  "",
  "application/x-www-form-urlencoded"
);
keywords("button input", "popoverTargetAction", "show", "toggle");
keywords("form", "method", "dialog", "get");
keywords("form", "enctype", "multipart/form-data", "application/x-www-form-urlencoded");
keywords("form", "autocomplete", "off", "on");
keywords("img", "decoding", "async", "auto");
keywords("img link script", "fetchPriority", "low", "auto");
keywords("template", "shadowRootMode", "closed", "");
keywords("th", "scope", "rowgroup", "");
keywords("track", "kind", "captions", "subtitles", "metadata");
read("*", "hidden", [
  [null, false],
  ["", true],
  ["false", true],
  ["UNTIL-FOUND", "until-found"]
]);
read("*", "translate", [
  [null, true],
  ["NO", false],
  ["yes", true],
  ["", true],
  ["none", true]
]);
read("*", "draggable", [
  [null, false],
  ["TRUE", true],
  ["", false],
  ["true ", false]
]);

const syntax = "common-microsyntaxes.html#";
read(
  "li",
  "value",
  [
    ["-2147483648", -2147483648],
    ["+2147483647", 2147483647],
    ["2147483648", 0],
    ["-2147483649", 0]
  ],
  "value",
  syntax + "signed-integers"
);
read(
  "td",
  "rowSpan",
  [
    ["-0", 0],
    ["-1", 1],
    ["00070.", 70],
    ["99999999999999999999999999999", 65534]
  ],
  "rowspan",
  syntax + "non-negative-integers"
);
read(
  "input",
  "readOnly",
  [
    ["READONLY", true],
    [null, false],
    ["no", true]
  ],
  "readonly",
  syntax + "boolean-attributes"
);
read(
  "track",
  "kind",
  [
    ["dEsCrIPTIONS", "descriptions"],
    [" chapters", "metadata"],
    [null, "subtitles"]
  ],
  "kind",
  syntax + "keywords-and-enumerated-attributes"
);
read(
  "img",
  "crossOrigin",
  [
    ["aNoNyMoUs", "anonymous"],
    [null, null],
    ["", "anonymous"],
    ["credentials", "anonymous"]
  ],
  "crossorigin",
  "urls-and-fetching.html#cors-settings-attributes"
);
read(
  "script",
  "fetchPriority",
  [
    ["HIGH", "high"],
    ["high ", "auto"],
    [null, "auto"]
  ],
  "fetchpriority",
  "urls-and-fetching.html#fetch-priority-attributes"
);
read(
  "iframe",
  "loading",
  [
    ["lazy", "lazy"],
    ["EAGER", "eager"],
    [" lazy", "eager"]
  ],
  "loading",
  "urls-and-fetching.html#lazy-loading-attributes"
);
read(
  "a",
  "referrerPolicy",
  [
    ["no-referrer", "no-referrer"],
    ["origin-when-cross-origin", "origin-when-cross-origin"],
    ["same-origin", "same-origin"],
    ["never", ""]
  ],
  "referrerpolicy",
  "urls-and-fetching.html#referrer-policy-attributes"
);
read(
  "img",
  "draggable",
  [
    [null, true],
    ["false", false],
    ["auto", true]
  ],
  "draggable",
  "dnd.html#the-draggable-attribute"
);
read(
  "div",
  "hidden",
  [
    [" hidden ", true],
    ["until-found ", true],
    ["until-found", "until-found"]
  ],
  "hidden",
  "interaction.html#the-hidden-attribute"
);
read(
  "div",
  "contentEditable",
  [
    ["TrUe", "true"],
    ["FALSE", "false"],
    [" plaintext-only", "inherit"]
  ],
  "contenteditable",
  "interaction.html#contenteditable"
);
read(
  "div",
  "dir",
  [
    ["Ltr", "ltr"],
    ["AUTO", "auto"],
    [" RTL", ""]
  ],
  "dir",
  "dom.html#the-dir-attribute"
);
attributes.push({
  id: "reflection-element-and-idl-name",
  feature:
    "sections/common-dom-interfaces.html#reflecting-content-attributes-in-idl-attributes",
  input: "<input checked><div checked></div><input defaultChecked>",
  property: "defaultChecked",
  context: "div",
  expected: "boolean true\nundefined\nboolean false\n"
});

read("*", "headingOffset", [
  [null, 0],
  ["-1", 0],
  ["5", 5],
  ["80", 8]
]);
read("*", "tabIndex", [
  [null, -1],
  ["+09", 9],
  ["-3", -3],
  ["- 2", -1]
]);
keywords("input", "colorSpace", "display-p3", "limited-srgb");
keywords("dialog", "closedBy", "closerequest", "none");
attributes.push(
  {
    id: "reflection-tab-index-defaults",
    feature: "sections/interaction.html#the-tabindex-attribute",
    input:
      '<button tabindex="bad"></button><input><a></a><div tabindex="2147483648"></div>',
    property: "tabIndex",
    context: "div",
    expected: "number 0\nnumber 0\nnumber 0\nnumber -1\n"
  },
  {
    id: "reflection-tab-index-summary",
    feature: "sections/interactive-elements.html#the-summary-element",
    input:
      "<details><div></div><summary></summary><summary></summary></details><summary></summary>",
    property: "tabIndex",
    context: "div",
    expected: "number -1\nnumber -1\nnumber 0\nnumber -1\nnumber -1\n"
  },
  {
    id: "reflection-translate-inherited",
    feature: "sections/dom.html#the-translate-attribute",
    input:
      "<section translate=no><b></b><div translate=invalid><i translate></i></div></section>",
    property: "translate",
    context: "div",
    expected: "boolean false\nboolean false\nboolean false\nboolean true\n"
  }
);

// Getter results, not the serialized input. The URL parser canonicalizes the
// scheme, host, default port, dot segments and a space in the path.
for (const [tags, property] of [
  ["a area base link", "href"],
  ["audio embed iframe img input script source track video", "src"],
  ["blockquote del ins q", "cite"],
  ["button input", "formAction"],
  ["form", "action"],
  ["object", "data"],
  ["video", "poster"]
]) {
  read(tags, property, [
    ["HTTPS://EXAMPLE.ORG:443/a/../b c", "https://example.org/b%20c"]
  ]);
}
read("audio video", "preload", [
  ["MeTadaTa", "metadata"],
  ["", "auto"]
]);
read("*", "autocapitalize", [
  ["ON", "sentences"],
  ["WORDS", "words"]
]);
read("*", "autocorrect", [
  ["off", false],
  ["on", true]
]);
read("*", "nonce", [
  [null, ""],
  ["x&amp;y", "x&y"]
]);
read("*", "spellcheck", [
  ["FaLsE", false],
  ["", true]
]);
read("*", "writingSuggestions", [
  ["FaLsE", "false"],
  ["true", "true"]
]);
read("input", "switch", [
  [null, false],
  ["false", true]
]);
read("img", "controls", [
  [null, false],
  ["false", true]
]);
read("link", "as", [
  ["ScRiPt", "script"],
  ["unknown-kind", ""]
]);
read("link", "disabled", [
  [null, false],
  ["", true]
]);
read("template", "shadowRootSlotAssignment", [
  ["MaNuAl", "manual"],
  ["named", "named"]
]);
read("template", "shadowRootCustomElementRegistry", [["local", "local"]]);
read("input select textarea", "autocomplete", [
  ["  HoMe   TEL ", "home tel"],
  ["unknown", ""]
]);
read("option", "value", [["x&amp;y", "x&y"]]);
for (const dimension of ["width", "height"]) {
  read("img", dimension, [
    ["032", 32],
    ["-2", 0]
  ]);
  attributes.push({
    id: `image-button-${dimension}`,
    feature: `attributes/input/${dimension}`,
    context: "div",
    property: dimension,
    input: `<input type=image ${dimension}=032><input type=text ${dimension}=20>`,
    expected: "number 32\nnumber 0\n"
  });
  // The index's 'picture' qualifier means a source inside a picture, not
  // an HTMLPictureElement getter. Only the source exposes these dimensions.
  attributes.push({
    id: `picture-source-${dimension}`,
    feature: `attributes/picture/${dimension}`,
    context: "div",
    property: dimension,
    input: `<picture><source ${dimension}=012 srcset=x><source ${dimension}=-1 srcset=y></picture>`,
    expected: "undefined\nnumber 12\nnumber 0\n"
  });
}
strings("template", "htmlFor=for");
strings("*", "htmlCustomElementRegistry=customelementregistry");

// Check the IDL conversion demanded by each section, including the differences
// between missing, mixed-case, invalid and out-of-range content attributes.
function section(
  chapter: string,
  anchor: string,
  tag: string,
  property: string,
  examples: Example[],
  attribute = property.toLowerCase()
) {
  read(tag, property, examples, attribute, `${chapter}.html#${anchor}`);
}

section(
  "common-dom-interfaces",
  "using-reflect-via-idl-extended-attributes",
  "label",
  "htmlFor",
  [
    [null, ""],
    ["a&amp;b", "a&b"]
  ],
  "for"
);
section(
  "common-dom-interfaces",
  "using-reflect-in-specifications",
  "input",
  "defaultChecked",
  [
    [null, false],
    ["false", true]
  ],
  "checked"
);
section("common-dom-interfaces", "common-dom-interfaces", "textarea", "rows", [
  ["0", 2],
  ["04", 4]
]);
section("dom", "the-lang-and-xml:lang-attributes", "span", "lang", [
  [null, ""],
  ["ES-py", "ES-py"]
]);
section("dom", "the-title-attribute", "div", "title", [
  ["a&#10;b", "a\nb"],
  [null, ""]
]);
section("dom", "global-attributes", "b", "hidden", [
  ["Until-Found", "until-found"],
  ["false", true]
]);
section(
  "dom",
  "attributes",
  "i",
  "className",
  [
    [null, ""],
    ["a  b  a", "a  b  a"]
  ],
  "class"
);
section("sections", "heading-levels-&-offsets", "article", "headingOffset", [
  ["20", 8],
  ["-1", 0],
  ["2", 2]
]);
section("browsers", "iframe-element-referrer-policy", "iframe", "referrerPolicy", [
  ["ORIGIN", "origin"],
  [" origin", ""]
]);
section("common-microsyntaxes", "common-parser-idioms", "ol", "start", [
  ["\t-002 rest", -2],
  ["- 1", 1]
]);
section("common-microsyntaxes", "numbers", "li", "value", [
  ["+00023.2", 23],
  ["-0", 0],
  ["9e2", 9]
]);
section("common-microsyntaxes", "common-microsyntaxes", "input", "required", [
  [null, false],
  ["0", true]
]);
section("input", "the-maxlength-and-minlength-attributes", "input", "maxLength", [
  [" -20", -1],
  ["10x", 10]
]);
section("input", "the-size-attribute", "input", "size", [
  ["-2", 20],
  ["0", 20],
  ["30", 30]
]);
section("input", "the-multiple-attribute", "input", "multiple", [
  ["false", true],
  [null, false]
]);
section("input", "the-placeholder-attribute", "input", "placeholder", [
  ["a &amp; b", "a & b"],
  [null, ""]
]);
section(
  "form-control-infrastructure",
  "setting-minimum-input-length-requirements:-the-minlength-attribute",
  "textarea",
  "minLength",
  [
    ["-1", -1],
    ["+12", 12]
  ]
);
section(
  "form-control-infrastructure",
  "form-submission-attributes",
  "button",
  "formMethod",
  [
    [null, ""],
    ["bad", "get"],
    ["POSt", "post"]
  ]
);
section("forms", "configuring-a-form-to-communicate-with-a-server", "form", "enctype", [
  ["TEXT/PLAIN", "text/plain"],
  ["bad", "application/x-www-form-urlencoded"]
]);
section(
  "forms",
  "improving-the-user-experience-on-mobile-devices",
  "input",
  "inputMode",
  [
    ["TEL", "tel"],
    ["custom", ""]
  ]
);
section(
  "interaction",
  "input-modalities:-the-inputmode-attribute",
  "textarea",
  "inputMode",
  [
    ["DECIMAL", "decimal"],
    ["number", ""]
  ]
);
section(
  "interaction",
  "input-modalities:-the-enterkeyhint-attribute",
  "input",
  "enterKeyHint",
  [
    ["NeXT", "next"],
    ["return", ""]
  ]
);
section("interaction", "the-accesskey-attribute", "button", "accessKey", [
  ["a&#32;b", "a b"],
  [null, ""]
]);
section("interaction", "the-autofocus-attribute", "textarea", "autofocus", [
  [null, false],
  ["off", true]
]);
section("interaction", "the-inert-attribute", "section", "inert", [
  [null, false],
  ["no", true]
]);
section("popover", "the-popover-attribute", "section", "popover", [
  [null, null],
  ["", "auto"],
  ["bad", "manual"]
]);
section("popover", "the-popover-target-attributes", "button", "popoverTargetAction", [
  [null, "toggle"],
  ["SHOW", "show"],
  ["bad", "toggle"]
]);
section("tables", "attributes-common-to-td-and-th-elements", "td", "colSpan", [
  ["0", 1],
  ["1024", 1000]
]);
section("embedded-content-other", "dimension-attributes", "video", "width", [
  ["45px", 45],
  ["-7", 0]
]);
section("canvas", "the-canvas-element", "canvas", "width", [
  [null, 300],
  ["0", 0],
  ["-1", 300]
]);
section("media", "the-track-element", "track", "kind", [
  [null, "subtitles"],
  ["INVALID", "metadata"],
  ["CaPtIoNs", "captions"]
]);
section("media", "the-video-element", "video", "playsInline", [
  [null, false],
  ["false", true]
]);
section(
  "media",
  "the-audio-element",
  "audio",
  "defaultMuted",
  [
    [null, false],
    ["no", true]
  ],
  "muted"
);
section("images", "attributes-common-to-source-and-img-elements", "source", "sizes", [
  ["(width &lt; 30em) 10em, 50vw", "(width < 30em) 10em, 50vw"],
  [null, ""]
]);
section("images", "when-to-obtain-images", "img", "loading", [
  ["LAZY", "lazy"],
  ["later", "eager"]
]);
section("urls-and-fetching", "nonce-attributes", "script", "nonce", [
  ["a&amp;b", "a&b"],
  [null, ""]
]);
