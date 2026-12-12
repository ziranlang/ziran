import { declaration, condition } from "./queries.ts";

// Grammar-only cases require both a valid sample and an invalid near miss.
// Test a production in its parent grammar wherever possible.
type Case = readonly [string, string, string, Record<string, number>, string, string?];
export const productionCases: Case[] = [];

function pair(feature: string, grammar: string, valid: string, invalid: string) {
  for (const [suffix, text, accepted] of [
    ["accept", valid, 1],
    ["reject", invalid, 0]
  ] as const) {
    productionCases.push([
      `parse-${feature}-${suffix}`,
      feature,
      text,
      { valid: accepted },
      "grammar",
      grammar
    ]);
  }
}

const rule = (name: string, valid: string, invalid: string) =>
  pair(`atrules/@${name}`, "@rule", `@${name}${valid}`, `@${name}${invalid}`);
rule("apply", " --accent(red);", " accent(red);");
rule("charset", ' "utf-8";', " utf-8;");
rule("color-profile", " --ink { src:url(ink.icc) }", " ink {}");
rule("contents", " { color: red }", " 5px {}");
rule("counter-style", " stars { system:cyclic }", " 12 {}");
rule("else", " media(width:20em) {p{width:20em}}", " 4px {}");
rule("environment-map", " { format:cube }", " cube {}");
rule("font-face", ' { font-family:"Folio";src:local("Folio") }', " bad {}");
rule("font-feature-values", ' "Folio", Mono { @styleset { alternate:3 } }', " 1 {}");
rule("font-palette-values", " --sepia {base-palette:light}", " sepia {}");
rule(
  "import",
  ' "print.css" layer(print) supports(display:grid) print;',
  " 5px print;"
);
rule("location", ' --item { pathname:"/item" }', " item {}");
rule("mixin", " --shadow(--color) {box-shadow:0 0 2px var(--color)}", " 1 {}");
rule("namespace", ' svg url("http://www.w3.org/2000/svg");', " svg 1;");
rule("navigation", " (from: --home) {p{color:red}}", " (from: start) {}");
rule("page", " intro:first, :left {size:A4}", " intro:middle {}");
rule("position-try", " --top {bottom:100%}", " top {}");
rule("private", " {color:red}", " external {}");
rule("starting-style", " {p{opacity:0}}", " p;");
rule("supports-condition", " --modern { result: true }", " modern {}");
rule("view-transition", " { navigation:auto }", " auto {}");
rule("when", " supports(display:grid) {p{display:grid}}", " supports(1:3) {}");
const margins = [
  "top-left-corner",
  "top-left",
  "top-center",
  "top-right",
  "top-right-corner",
  "bottom-left-corner",
  "bottom-left",
  "bottom-center",
  "bottom-right",
  "bottom-right-corner",
  "left-top",
  "left-middle",
  "left-bottom",
  "right-top",
  "right-middle",
  "right-bottom"
];
for (const box of margins) {
  pair(
    `atrules/@${box} for @page`,
    "<page-margin-rule>",
    `@${box} { content: "Title" }`,
    `@${box} main {content:"Title"}`
  );
}
for (const name of [
  "annotation",
  "character-variant",
  "historical-forms",
  "ornaments",
  "styleset",
  "stylistic",
  "swash"
]) {
  pair(
    `atrules/@${name} for @font-feature-values`,
    "<font-feature-rule>",
    `@${name} { fancy: 1 }`,
    `@${name} { fancy: 1px }`
  );
}

function descriptor(owner: string, name: string, valid: string, invalid: string) {
  const key = `@${owner}/${name}`;
  pair("descriptors/" + key, key, valid, invalid);
}

descriptor("color-profile", "components", "cyan, magenta, yellow, black", "cyan, 2");
descriptor("color-profile", "rendering-intent", "absolute-colorimetric", "absolute");
descriptor("color-profile", "src", "url(profile.icc)", "profile");
descriptor("container", "fallback", "--left flip-inline", "--left spin");
for (const name of ["scrolled", "scrollable"]) {
  descriptor("container", name, "inline-start", "inline-middle");
}
descriptor("container", "snapped", "both", "left");
descriptor("container", "stuck", "right", "x");
const counter = (name: string, yes: string, no: string) =>
  descriptor("counter-style", name, yes, no);
counter("additive-symbols", '5 "V", 1 "I"', '5 "V", -1 "I"');
counter("fallback", "decimal", "9");
counter("negative", '"(" ")"', '"(" ")" "!"');
counter("pad", '2 "0"', '-2 "0"');
counter("prefix", '"["', "2px");
counter("range", "1 5, 10 infinite", "1 5, 10");
counter("speak-as", "spell-out", "2");
counter("suffix", '"] "', '"a" "b"');
counter("symbols", '"○" "●"', '"○" 5');
counter("system", "fixed 3", "fixed 3.5");
descriptor("environment-map", "format", "equirectangular", "spherical");
descriptor("environment-map", "src", "url(a) url(b)", "url(a) green");
const face = (name: string, yes: string, no: string) =>
  descriptor("font-face", name, yes, no);
for (const name of ["ascent-override", "descent-override", "line-gap-override"]) {
  face(name, "95% 80%", "95% -80%");
}
for (const owner of ["font-face", "font-feature-values"]) {
  descriptor(owner, "font-display", "swap", "wait");
}
face("font-family", '"Atlas"', '"Atlas", serif');
face("font-feature-settings", '"liga" 1, "kern" on', '"kern" -1');
face("font-language-override", '"TRK"', "TRK");
face("font-named-instance", '"Book"', "Book");
face("font-size", "11 15", "11px 15px");
face("font-style", "oblique 10deg 18deg", "oblique 91deg");
face("font-variation-settings", '"wdth" 80', '"wdth" 80px');
face("font-weight", "250 850", "250 1100");
face("font-width", "75% 110%", "75% 110px");
face("size-adjust", "90%", "-15%");
face(
  "src",
  'local("Atlas"), url(atlas.woff2) format(woff2) tech(variations)',
  "url(a) format(unknown)"
);
for (const kind of ["subscript", "superscript"]) {
  face(`${kind}-size-override`, "from-font 70%", "from-font -70%");
  face(`${kind}-position-override`, "-12% 5%", "-12px 5%");
}
face("unicode-range", "U+20-7E, U+4??", "U+20-7E, U+110000");
descriptor("font-palette-values", "base-palette", "2", "-1");
descriptor("font-palette-values", "font-family", '"Breeze", Atlas', '"Breeze", 3');
descriptor(
  "font-palette-values",
  "override-colors",
  "0 red, 2 #abcdef",
  "0 red, -2 blue"
);
descriptor("page", "bleed", "3mm", "3s");
descriptor("page", "marks", "crop cross", "cross cross");
descriptor("page", "page-margin-safety", "clamp", "safe");
descriptor("page", "page-orientation", "rotate-left", "left");
descriptor("page", "size", "A4 landscape", "A4 1cm");
descriptor("view-transition", "navigation", "auto", "manual");
descriptor("view-transition", "types", "slide expand", "slide none");

function type(name: string, grammar: string, yes: string, no: string) {
  pair("types/" + name, grammar, yes, no);
}

function fn(name: string, grammar: string, yes: string, no: string) {
  pair("functions/" + name, grammar, yes, no);
}

function property(name: string, prop: string, yes: string, no: string) {
  productionCases.push(declaration("types/" + name, prop, yes, no));
}

fn(
  "calc-interpolate()",
  "<css-function>",
  "calc-interpolate(50%, 0: 1em, 1: 3em)",
  "calc-interpolate(50%, 0: red, 1: 3em)"
);
fn(
  "color-interpolate()",
  "<css-function>",
  "color-interpolate(0.4 in srgb, 0: red, 1: blue)",
  "color-interpolate(0.4 in srgb, 0: 3px, 1: blue)"
);
fn(
  "control-value()",
  "<css-function>",
  "control-value(<number>)",
  "control-value(<length>)"
);
fn("cycle()", "<css-function>", "cycle(circle, disc, square)", "cycle(circle,,square)");
fn(
  "first-valid()",
  "<css-function>",
  "first-valid(unknown(5), 5px)",
  "first-valid(unknown(5),)"
);
fn(
  "hdr-color()",
  "<css-function>",
  "hdr-color(white 1, #ff0 2)",
  "hdr-color(white -1, #ff0 2)"
);
fn(
  "interpolate()",
  "<css-function>",
  "interpolate(30% of fade)",
  "interpolate(30% of 8)"
);
fn("media()", "<if-test>", "media(width: 48em)", "media(42: 48em)");
fn(
  "param()",
  "<css-function>",
  "param(--tint <color>: blue)",
  "param(tint <color>: blue)"
);
fn("supports()", "<if-test>", "supports(display: grid)", "supports(display grid)");
fn(
  "transform-interpolate()",
  "<css-function>",
  "transform-interpolate(.3, 0: rotate(10deg), 1: scale(2))",
  "transform-interpolate(.3, 0: rotate(10deg), 1: scale(red))"
);
fn(
  "type() for @function",
  "<css-type>",
  "type(<length> | auto)",
  "type(<bogus> | auto)"
);
fn(
  "url-pattern()",
  "<navigation-location>",
  'url-pattern("/items/:id")',
  "url-pattern(3)"
);
for (const [modifier, yes, no] of [
  ["cross-origin", "anonymous", "friends"],
  ["integrity", '"sha256-abc"', "3"],
  ["referrer-policy", "no-referrer", "never"]
]) {
  fn(
    `${modifier}() for <request-url-modifier>`,
    "<url>",
    `url("item" ${modifier}(${yes}))`,
    `url("item" ${modifier}(${no}))`
  );
  type(
    `${modifier}-modifier for <request-url-modifier>`,
    "<resource>",
    `"icon" ${modifier}(${yes})`,
    `"icon" ${modifier}(${no})`
  );
}
productionCases.push(
  declaration(
    "functions/repeat() for <auto-repeat-line-color>,<auto-repeat-line-style>,<auto-repeat-line-width>,<repeat-line-color>,<repeat-line-style>,<repeat-line-width>",
    "column-rule-width",
    "repeat(3, 2px, 4px)",
    "repeat(0, 2px, 4px)"
  )
);
for (const [name, yes, no] of [
  ["::nth-fragment()", "p::nth-fragment(2n+1)", "p::nth-fragment(2px)"],
  [":link-to()", "a:link-to(--home)", "a:link-to(3)"]
]) {
  productionCases.push(
    condition("selectors/" + name, `selector(${yes})`, `selector(${no})`)
  );
}
for (const side of ["first", "left", "right"]) {
  pair(
    `selectors/:${side}`,
    "<page-selector>",
    `chapter:${side}`,
    `chapter:${side}(1)`
  );
}
pair(
  "selectors/:nth()",
  "<page-selector>",
  ":nth(2n + 1 of chapter)",
  ":nth(2px of chapter)"
);

property("3d-position", "transform-origin", "left top 3px", "left top 3deg");
property("age for voice-family", "voice-family", "young male 2", "teen male 2");
type("anchored-in-parens", "<anchor-group>", "(fallback: --top)", "(fallback: above)");
type("anchored-query", "<anchor-query>", "not (fallback: --top)", "not (fallback: 20)");
property(
  "animation-action",
  "animation-trigger",
  "--appear play pause",
  "--appear play stop"
);
type("any-value", "<any-value>", "{foo(1, 2)} [3]", "{foo(1, 2)} [3)");
type(
  "at-rule-list",
  "<font-feature-rule>+",
  "@swash {a:1} @ornaments {b:2}",
  "@swash {a:1} p {b:2}"
);
property("attr-args", "content", 'attr(title,"Untitled")', 'attr(4,"Untitled")');
for (const [kind, one, two, bad] of [
  ["color", "red", "blue", "3px"],
  ["style", "solid", "dotted", "green"],
  ["width", "1px", "thick", "dashed"]
]) {
  const key = `column-rule-${kind}`;
  property(
    `auto-line-${kind}-list`,
    key,
    `${one}, repeat(auto, ${two}), ${one}`,
    `repeat(auto, ${one}), repeat(auto, ${two})`
  );
  property(
    `auto-repeat-line-${kind}`,
    key,
    `repeat(auto, ${one}, ${two})`,
    `repeat(auto, ${one}, ${bad})`
  );
  property(`line-${kind}-list`, key, `${one}, ${two}`, `${one}, ${bad}`);
  property(
    `line-${kind}-or-repeat`,
    key,
    `${two}, repeat(2, ${one})`,
    `${two}, repeat(2, ${bad})`
  );
  property(
    `repeat-line-${kind}`,
    key,
    `repeat(3, ${one}, ${two})`,
    `repeat(-1, ${one}, ${two})`
  );
}
type(
  "base-descriptor",
  "<location-descriptor>",
  "base-url: document",
  "base-url: base"
);
type(
  "boolean-condition",
  "@rule",
  "@when media(width:42em) or supports(display:grid) {}",
  "@when media(width:42em) xor supports(display:grid) {}"
);
type(
  "boolean-expr",
  "<boolean-expr>",
  "not supports(display:grid)",
  "supports(display:grid) and"
);
for (const side of ["bottom", "left", "right", "top"]) {
  type(side, "<side-offset>", `${side} 10%`, `${side} 10s`);
}
type("box", "<box>", "content-box", "content");
property(
  "calc-size-basis",
  "width",
  "calc-size(max-content, size + 3px)",
  "calc-size(far, size + 3px)"
);
type(
  "color-font-tech",
  "@font-face/src",
  "url(x) tech(color-COLRv1)",
  "url(x) tech(color-COLRv2)"
);
type("composite-mode", "<composite-mode>", "source-atop", "source");
property("content-level", "bookmark-label", "content(text)", "content(other)");
type("css-type", "<parameter>", "--n type(<number>)", "--n type(<blob>)");
type("custom-arg", "<custom-selector>", "$arg :--icon", "$3 :--icon");
type("custom-color-space", "<custom-params>", "--ink .2 .4 .8", "ink .2 .4 .8");
type("custom-params", "<custom-params>", "--warm 5% none 1", "--warm 5em none 1");
type("custom-selector", "<custom-selector>", ":--title", ":title");
property("dasharray", "stroke-dasharray", "1px,2px,5%", "1px,-2px,5%");
type("dashed-function", "@rule", "@apply --fill(5px);", "@apply fill(5px);");
type("dashndashdigit-ident", "<anb>", "-n-3", "-n-x");
property("decibel for voice-volume", "voice-volume", "loud -3dB", "loud -3s");
type(
  "declaration-rule-list",
  "<page-item>+",
  'size:A4; @top-center {content:"Title"}',
  "size:A4; @top-center {content 4}"
);
type("dimension", "<dimension>", "12.5fr", "12.5");
property("env-args", "padding-top", "env(safe-area-inset-top,4px)", "env(2,4px)");
type("extension-name", "<custom-selector>", ":--link", ":--");
type("font-feature-index", "<font-feature-decl>", "fancy: 14 3", "fancy: 1.5");
type(
  "font-feature-value-type for @font-feature-values",
  "<font-feature-rule>",
  "@styleset {alt:3}",
  "@other {alt:3}"
);
type(
  "font-features-tech",
  "@font-face/src",
  "url(a) tech(features-aat)",
  "url(a) tech(features-xyz)"
);
type("font-format", "@font-face/src", "url(a) format(woff2)", "url(a) format(woff3)");
type("font-src", "@font-face/src", 'local("Folio")', "local(5)");
type(
  "font-src-list",
  "@font-face/src",
  'local("Folio"),url(f.woff)',
  'local("Folio"),3'
);
type(
  "font-tech",
  "@font-face/src",
  "url(a) tech(variations,palettes)",
  "url(a) tech(variations,bold)"
);
property("frequency-percentage", "voice-pitch", "medium 4kHz", "medium 4pt");
property(
  "gap-auto-repeat-rule",
  "column-rule",
  "repeat(auto, 1px solid red)",
  "repeat(auto, 1px solid dashed)"
);
property(
  "gap-auto-rule-list",
  "row-rule",
  "solid, repeat(auto, dotted), red",
  "repeat(auto, solid), repeat(auto, red)"
);
property(
  "gap-repeat-rule",
  "row-rule",
  "repeat(3, dotted, red)",
  "repeat(0, dotted, red)"
);
property("gap-rule", "column-rule", "red solid 2px", "red blue 2px");
property("gap-rule-list", "row-rule", "red, 2px dashed", "red, 2px 4px");
property("gap-rule-or-repeat", "row-rule", "red,repeat(2,dotted)", "red,repeat(2,2s)");
property("gender for voice-family", "voice-family", "old female 2", "old unknown 2");
property("generic-voice", "voice-family", "child neutral 1", "child neutral 0");
type("id", "<hash-id>", "#item", "#123");
type("ident-arg", "<ident-args>", '"row" 2 heading', '"row" 2.1 heading');
type("ident-args", "ident(<ident-args>)", 'ident("slot" 3)', "ident(3px)");
type(
  "if-args",
  "<css-function>",
  "if(supports(display:grid):grid;else:block)",
  "if(supports(display:grid) grid;else:block)"
);
type(
  "if-args-branch",
  "<branches>",
  "media(width:30em):10px;else:3px;",
  "media(width:30em):10px;else 3px;"
);
type("if-branch", "<if-branch>", "else: 24px", "else 24px");
type("if-condition", "<if-branch>", "not media(width:40em):red", "not 5px:red");
type("if-test", "<if-test>", "style(--mode: light)", "style(3:light)");
type(
  "import-conditions",
  "@rule",
  '@import "a.css" supports(display:grid) screen;',
  '@import "a.css" supports(4:5) screen;'
);
type(
  "inherit-args",
  "inherit(<inherit-args>)",
  "inherit(--tone, blue)",
  "inherit(tone, blue)"
);
type("init-descriptor", "<location-descriptor>", 'pathname: "/work"', "pathname: 3");
type(
  "init-descriptor-name",
  "<location-descriptor>",
  'hostname: "waozi.xyz"',
  'host: "waozi.xyz"'
);
type(
  "input-position for calc-interpolate(),calc-interpolate(),color-interpolate(),color-interpolate(),interpolate(),interpolate(),transform-interpolate(),transform-interpolate()",
  "<numeric-stop>",
  "10% 15%: 2em",
  "red 15%: 2em"
);
property("inset-value", "column-rule-inset", "overlap-join 4px", "overlap-join 4deg");
type("layout-box", "<shape-box>", "margin-box", "fill-box");

type(
  "location-descriptor",
  "<location-descriptor>",
  'pattern:url-pattern("/items/*")',
  'pattern: "/items/*"'
);
type("location-name", "<navigation-location>", "--article", "article");
type(
  "location-rule",
  "@rule",
  '@location --root { pathname:"/" }',
  '@location root { pathname:"/" }'
);
property("marker-ref", "marker-start", "url(#arrow)", "#arrow");
type(
  "media-import-condition",
  "@rule",
  '@import "a.css" screen and (width:600px);',
  '@import "a.css" screen and (1:2);'
);
type(
  "namespace-prefix",
  "@rule",
  '@namespace svg "http://www.w3.org/2000/svg";',
  '@namespace 7 "http://www.w3.org/2000/svg";'
);
type(
  "navigation-condition",
  "<navigation-condition>",
  "(from:--a) and (to:--b)",
  "(from:--a) xor (to:--b)"
);
type("navigation-in-parens", "<navigation-group>", "(phase:ready)", "(phase:idle)");
type(
  "navigation-location",
  "<navigation-test>",
  'to:url-pattern("/home")',
  "to:url-pattern(8)"
);
type(
  "navigation-location-between-test",
  "<navigation-test>",
  "between: --a and --b",
  "between: --a or --b"
);
type("navigation-location-test", "<navigation-test>", "at: url(/work)", "at: 4");
type(
  "navigation-phase-keyword",
  "<navigation-test>",
  "phase:committed",
  "phase:closed"
);
type(
  "navigation-phase-test",
  "<navigation-group>",
  "(phase:loading)",
  "(phase loading)"
);
type("navigation-relation", "<navigation-test>", "from:--home", "via:--home");
type("navigation-test", "<navigation-group>", "(history:traverse)", "(history:jump)");
type(
  "navigation-type-keyword",
  "<navigation-test>",
  "history:forward",
  "history:later"
);
type(
  "navigation-type-test",
  "<navigation-condition>",
  "not (history:reload)",
  "not (history:refresh)"
);
type("number-optional-number", "<number-pair>", "1.5 2", "1.5 2 3");
type("page-selector", "@rule", "@page chapter:left {}", "@page chapter::left {}");
type(
  "page-selector-list",
  "@rule",
  "@page index:first, :right {}",
  "@page index:first, {}"
);
type("page-size for size", "@page/size", "landscape JIS-B5", "landscape A7");
property("paint", "fill", "child(2)", "child(2px)");
type(
  "param-spec",
  "<parameter-value>",
  "--size <length>: 10px",
  "--size <unknown>: 10px"
);
type(
  "pattern-descriptor",
  "<location-descriptor>",
  'pattern:url-pattern("/user/:id")',
  "pattern:url-pattern(12)"
);
property("pointer-axis", "animation-timeline", "pointer(inline)", "pointer(depth)");
property(
  "pointer-source",
  "animation-timeline",
  "pointer(self x)",
  "pointer(parent x)"
);
type("points", "<points>#", "2 3, 4 5", "2 3, 4em 5");
type("position-area-query", "@container/fallback", "left top", "left right");
type(
  "progress-source",
  "<interpolation-start>",
  "scroll(root x) by ease",
  "scroll(root z) by ease"
);
type("pseudo-page", "<page-selector>", "chapter:blank", "chapter:empty");
type("quirky-color", "<quirky-color>", "ff00aa", "ff00ag");
type("quirky-length", "<quirky-length>", "12", "12deg");
type("random-cache-key", "<random-key>", "--seed element-scoped", "--seed 2px");
type(
  "random-item-args",
  "random-item(<random-choice>)",
  "random-item(--key, red, blue)",
  "random-item(key, red, blue)"
);
type("random-key", "<random-key>", "fixed .25", "fixed 1.5");
type("random-ua-ident", "<random-scope>", "--key layout", "--key 4");
type(
  "request-url-modifier",
  "<url>",
  'url("photo" cross-origin(anonymous))',
  'url("photo" cross-origin(5))'
);
type(
  "safe-printable-inset",
  "env(<safe-printable-inset>)",
  "env(safe-printable-inset-left)",
  "env(safe-printable-inset-x)"
);
type("scroll-state-feature", "<scroll-feature>", "stuck: top", "stuck: center");
type(
  "scroll-state-in-parens",
  "<scroll-group>",
  "(scrolled: inline)",
  "(scrolled: both)"
);
type(
  "scroll-state-query",
  "<scroll-query>",
  "(stuck:top) and (snapped:both)",
  "(stuck:top) and (snapped:left)"
);
type(
  "segment-options for calc-interpolate(),color-interpolate(),interpolate(),transform-interpolate()",
  "<numeric-tween>",
  ".3 by ease-in, 0: 3px, 1: 5px",
  ".3 by red, 0: 3px, 1: 5px"
);
property("semitones for voice-pitch", "voice-pitch", "+3st", "+3px");
property(
  "shape-command",
  "clip-path",
  "shape(from 0 0, line to 10px 20px, close)",
  "shape(from 0 0, line over 10px 20px, close)"
);
property(
  "size-keyword for calc-size()",
  "width",
  "calc-size(fit-content, size)",
  "calc-size(full, size)"
);
type("source-size", "<source-size>", "(width:40em) 20em", "(width:40em) 20s");
type(
  "source-size-list",
  "<source-list>",
  "auto, (width:40em) 30em, 100vw",
  "auto, (width:40em) 30em,"
);
type("source-size-value", "<source-list>", "80vw", "70%");
type("style-feature", "<style-query>", "--tone: navy", "3: navy");
type("style-feature-boolean", "<style-feature>", "--compact", "4em");
type("style-feature-name", "<style-feature>", "color: red", "#color: red");
type("style-feature-plain", "<style-feature>", "--size: 23px", "--size 23px");
type(
  "style-feature-value",
  "<style-feature>",
  "--accent: rgb(0 10 30)",
  "--accent: rgb(0 10 30]"
);
type("style-in-parens", "<style-group>", "(--size: 24px)", "(--size 24px)");
type("style-range", "<style-range>", "10px < --size <= 30px", "10px < --size >= 30px");
type("style-range-value", "<style-range>", "--size > 23px", "--size > #bad");
type(
  "supports-condition-name",
  "@rule",
  "@supports-condition --grid {}",
  "@supports-condition grid {}"
);
type("supports-env-fn", "env(<ident>)", "env(safe-area-inset-top)", "env(4px)");
type(
  "supports-import-condition",
  "@rule",
  '@import "a.css" supports(display:grid);',
  '@import "a.css" supports(display grid);'
);
type(
  "supports-named-feature-fn",
  "named-feature(<ident>)",
  "named-feature(grid)",
  "named-feature(2)"
);
property("svg-paint", "stroke", "child(1)", "child(solid)");
type("symbol", "@counter-style/symbols", '"a" url(b.svg)', '"a" 3');
type("symbolic-glyph", "<symbolic-glyph>", "disclosure-open", "triangle");
type("syntax", "<type-syntax>", "<length>+ | auto", "<length>+ | ");
type("syntax-combinator", "<type-syntax>", "<color> | none", "<color> / none");
type("syntax-component", "<type-syntax>", "<transform-list>", "<transform-list>#");
type("syntax-multiplier", "<syntax-component>", "<angle>#", "<angle>?");
type("syntax-single-component", "<syntax-unit>", "<angle>", "<angles>");
type("syntax-string", "<type-syntax>", '"<color> | auto"', '"<color> | auto\n"');
type("syntax-type-name", "<syntax-unit>", "<length-percentage>", "<point>");
type("target-contrast", "<contrast-check>", "wcag2(aa large)", "wcag2(aa huge)");
type("target-name", "<target-name>", "details", "10px");
type("time-percentage", "<time-percentage>", "350ms", "350hz");
property(
  "timeline-range-center-subject",
  "animation-range-end",
  "subject 20%",
  "subject 20s"
);
type("type", "<control-type>", "<string>", "<color>");
type(
  "unicode-range-token",
  "@font-face/unicode-range",
  "U+1F300-1F5FF",
  "U+1F5FF-1F300"
);
type("uri", "<url>", "url(icon.svg)", "url(icon bad.svg)");
type(
  "url-modifier",
  "<url>",
  'url("photo" integrity("sha256-abc"))',
  'url("photo" integrity(3))'
);
property(
  "url-set for cursor",
  "cursor",
  "url(hand.svg) 4 4, pointer",
  "url(hand.svg) 4, pointer"
);
type(
  "view-transition-type",
  "@view-transition/types",
  "forward sheet",
  "forward initial"
);
property(
  "voice-family-name for voice-family",
  "voice-family",
  '"Ada Voice", female',
  '"Ada Voice", 5'
);
type("wcag2", "<contrast-check>", "wcag2(4.5)", "wcag2(-1)");
type(
  "whole-value",
  "<css-function>",
  "cycle(2px solid red, 0)",
  "cycle(2px solid red, )"
);
