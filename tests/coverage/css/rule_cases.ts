// Each stylesheet runs against main.container > div#target.card.selected.
// The asserted width comes from the cascade, including any variable substitution.
function width(feature: string, sheet: string) {
  return [`cascade-${feature}`, feature, sheet, { width: 37 }, "sheet"] as const;
}

// The target is child 3 of 5 in tree mode. Exercise token boundaries from
// CSS Syntax 3 §6 through actual matching, with a later non-matching rule.
const nth: [string, string, string][] = [
  ["n-dimension", "3n", "4n"],
  ["ndash-dimension", "2n- 1", "2n- 2"],
  ["ndashdigit-dimension", "2n-1", "2n-2"],
  ["ndashdigit-ident", "n-3", "-n+2"],
  ["signed-integer", "2n +1", "2n +2"],
  ["signless-integer", "2n + 1", "2n + 2"]
];

const container = ".container{container:panel / size;width:200px;height:100px}";
const sizes: Record<string, [string, string]> = {
  width: ["200px", "100px"],
  height: ["100px", "200px"],
  "inline-size": ["200px", "100px"],
  "block-size": ["100px", "200px"],
  "aspect-ratio": ["2/1", "1/2"],
  orientation: ["landscape", "portrait"]
};

function containerQuery(feature: string, match: string, miss: string) {
  return width(
    feature,
    container +
      `@container ${match}{#target{width:37px}}@container ${miss}{#target{width:91px}}`
  );
}

function nestedMedia(id: string, sheet: string, mode: "sheet" | "narrow" = "sheet") {
  return [
    `nested-media-${id}`,
    "types/media-query",
    sheet,
    { width: 37 },
    mode
  ] as const;
}

// A browser drops a rule it cannot use, with its whole selector list, and
// keeps the rest of the sheet.
function skipped(id: string, sheet: string) {
  return [`skip-${id}`, "properties/width", sheet, { width: 37 }, "sheet"] as const;
}

const registration =
  '@property --gap{syntax:"<length>";inherits:false;initial-value:37px}';
const readGap = "#target{width:var(--gap)}";

export const ruleCases = [
  width(
    "atrules/@when",
    "@when supports(display:grid) and media(min-width:600px){#target{width:37px}} @else {#target{width:91px}}"
  ),
  width(
    "atrules/@else",
    "@when media(max-width:400px){#target{width:91px}} @else supports(display:flex){#target{width:37px}} @else {#target{width:92px}}"
  ),
  width("functions/first-valid()", "#target{width:first-valid(none,red,37px,22px)}"),
  [
    "first-valid-nested-commas",
    "functions/first-valid()",
    "color:first-valid(30px,rgb(18,52,86),black)",
    { color: 0x123456 },
    "inline"
  ] as const,
  width(
    "selectors/:has()",
    "main:has(> .selected) .card{width:37px}main:has(.missing) .card{width:91px}"
  ),
  ...nth.map(
    ([type, match, miss]) =>
      [
        `nth-${type}`,
        `types/${type}`,
        `#target:nth-child(${match}){width:37px}#target:nth-child(${miss}){width:91px}`,
        { width: 37 },
        "tree"
      ] as const
  ),
  width("selectors/&", ".card{&.selected{width:37px}&.missing{width:91px}}"),
  width(
    "types/relative-selector",
    ".container{> .card{width:37px}+ .card{width:91px}}"
  ),
  width(
    "types/relative-selector-list",
    ".container{> .missing, > .selected{width:37px}}"
  ),
  width(
    "atrules/@layer",
    "@layer base, theme;@layer theme{.card{width:37px}}@layer base{#target{width:91px}}"
  ),
  width(
    "types/layer-name",
    "@layer ui.base, ui.detail;@layer ui.detail{.card{width:37px}}@layer ui.base{.card{width:91px}}"
  ),
  width(
    "atrules/@scope",
    "@scope (.container){:scope > .card{width:37px}}@scope (.other){.card{width:91px}}"
  ),
  width(
    "types/scope-start",
    "@scope (aside, main){.card{width:37px}}@scope (article){.card{width:91px}}"
  ),
  width(
    "types/scope-end",
    "@scope (main) to (.other){.card{width:37px}}@scope (main) to (.selected){.card{width:91px}}"
  ),
  width(
    "types/scope-boundaries",
    "@scope (.container) to (.hidden){:scope > #target{width:37px}}"
  ),
  width(
    "atrules/@custom-media",
    "@custom-media --wide (width >= 900px);@media (--wide){#target{width:37px}}"
  ),
  width(
    "atrules/@custom-selector",
    "@custom-selector :--item .card, .tile;:--item{width:37px}"
  ),
  width(
    "atrules/@property",
    '@property --ratio{syntax:"<number>";inherits:false;initial-value:2}#target{width:calc(var(--ratio) * 18.5px)}'
  ),
  width(
    "descriptors/@property/inherits",
    registration + ".container{--gap:91px}" + readGap
  ),
  width("descriptors/@property/initial-value", registration + readGap),
  width("descriptors/@property/syntax", registration + "#target{--gap:red}" + readGap),
  width(
    "atrules/@function",
    "@function --double(--x <length>) returns <length>{result:calc(var(--x) * 2)}#target{width:--double(18.5px)}"
  ),
  width(
    "descriptors/@function/result",
    "@function --measure(){result:91px;result:37px}#target{width:--measure()}"
  ),
  width(
    "types/function-parameter",
    "@function --add(--x <length>, --y <length>){result:calc(var(--x) + var(--y))}#target{width:--add(30px, 7px)}"
  ),
  width(
    "types/default-value",
    "@function --gap(--n <length>:37px){result:var(--n)}#target{width:--gap()}"
  ),
  width(
    "atrules/@container",
    container + "@container panel (width > 150px){#target{width:37px}}"
  ),
  ...Object.entries(sizes).map(([name, [match, miss]]) =>
    containerQuery(
      `descriptors/@container/${name}`,
      `(${name}:${match})`,
      `(${name}:${miss})`
    )
  ),
  containerQuery(
    "types/container-condition",
    "panel (width:200px)",
    "sidebar (width:200px)"
  ),
  containerQuery(
    "types/container-query",
    "(width > 150px) and (height < 120px)",
    "(width > 150px) and (height > 120px)"
  ),
  containerQuery(
    "types/container-query-list",
    "(width < 10px), panel (height:100px)",
    "(width < 10px), panel (height:90px)"
  ),
  containerQuery(
    "types/query-in-parens",
    "not ((width < 100px) or (height > 150px))",
    "not ((width < 100px) or (height < 150px))"
  ),
  containerQuery(
    "types/size-feature",
    "(100px < width < 250px)",
    "(50px < width < 100px)"
  ),
  width(
    "types/style-query",
    ".container{--mode:wide}@container style(--mode:wide){#target{width:37px}}@container style(--mode:narrow){#target{width:91px}}"
  ),
  skipped("pseudo-element", ".card::-moz-range-thumb{width:0}#target{width:37px}"),
  skipped("selector-list", "#target{width:37px}#target,.card::unknown{width:91px}"),
  // Selectors 4: an unknown ::-webkit- name is valid and matches nothing, so the
  // rest of its list applies. With an argument it is invalid like any other.
  skipped(
    "webkit-pseudo-element",
    "#target{width:91px}#target,.card::-webkit-scrollbar-thumb:hover{width:37px}"
  ),
  skipped("webkit-match", "#target{width:37px}#target::-WebKit-scrollbar{width:91px}"),
  skipped(
    "webkit-function",
    "#target{width:37px}#target,.card::-webkit-part(x){width:91px}"
  ),
  skipped(
    "pseudo-class",
    "#target{width:37px}#target:-moz-focusring,#target{width:91px}"
  ),
  skipped("nested-rule", "#target{&::unknown{width:91px}width:37px}"),
  nestedMedia("match", "#target{width:91px;@media (width >= 600px){width:37px}}"),
  nestedMedia(
    "miss",
    "#target{width:37px;@media (width >= 600px){width:91px}}",
    "narrow"
  ),
  nestedMedia(
    "phone",
    "#target{width:91px;@media (width < 600px){width:37px}}",
    "narrow"
  ),
  nestedMedia("selector", ".container{@media screen{& > .card{width:37px}}}"),
  nestedMedia(
    "supports",
    "#target{width:91px;@media screen{@supports (display:grid){width:37px}@supports (display:unknown){width:92px}}}"
  ),
  nestedMedia(
    "inside-supports",
    ".container{@supports (display:flex){@media (width < 600px){& > .card{width:37px}}@media print{.card{width:91px}}}}",
    "narrow"
  ),
  nestedMedia(
    "supports-parents",
    "#target{width:37px;@supports (display:unknown){@media screen{width:91px}}@media print{@supports (display:grid){width:92px}}}"
  ),
  nestedMedia(
    "parents",
    "#target{width:37px;@media print{@media screen{width:92px}}}@media print{#target{@media screen{width:91px}}}"
  ),
  nestedMedia(
    "priority",
    "#target{width:91px;@media print,screen{width:37px!important}width:92px}"
  ),
  nestedMedia(
    "siblings",
    ".card{@media print{width:91px}@media screen{width:37px}@media print{width:92px}}"
  ),
  nestedMedia("scope", ".card{width:37px}.missing{@media screen{.card{width:91px}}}"),
  nestedMedia(
    "custom",
    "@custom-media --wide (width >= 900px);#target{@media (--wide){width:37px}}"
  ),
  nestedMedia(
    "order",
    "#target{@media (min-width:1px),print{width:91px;.a{width:92px}}width:37px}"
  ),
  skipped(
    "at-sign-in-string",
    '#target{width:91px}#target:not([title="@"]){width:37px}'
  ),
  skipped(
    "unclosed-string",
    "@page{content:'open\n}#target{width:37px}.late{content:'x'}"
  ),
  skipped("brace-in-value", "@page{src:url(a}b);margin:0}#target{width:37px}"),
  skipped(
    "block-at-rule",
    '@page :first{margin:1in;@top-center{content:"}"}}#target{width:37px}'
  ),
  skipped(
    "statement-at-rule",
    '@charset "utf-8";@namespace svg url(http://www.w3.org/2000/svg);#target{width:37px}'
  ),
  skipped("declaration-at-rule", "#target{@apply --mixin;width:37px}"),
  skipped(
    "at-rule-in-media",
    "@media (min-width:1px){@font-feature-values Foo{@swash{fancy:1}}@bogus;#target{width:37px}}"
  ),
  skipped("font-face", "@font-face{font-family:X;src:url(x.ttf)}#target{width:37px}")
];
