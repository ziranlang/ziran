type StyleCase = readonly [string, string, string, Record<string, unknown>, "sheet"];
export const cases: StyleCase[] = [];

function query(
  id: string,
  condition: string,
  supported: boolean,
  feature = "atrules/@supports"
) {
  cases.push([
    "supports-" + id,
    feature,
    `#target{width:3px}@supports ${condition}{#target{width:37px}}`,
    { width: supported ? 37 : 3 },
    "sheet"
  ]);
}

query("declaration", "(display:flex)", true, "types/supports-decl");
query("unknown-property", "(future-layout:enabled)", false);
query("invalid-value", "(display:future-layout)", false);
query("case", "(DISPLAY: flex)", true);
query("important", "(width:37px!important)", true);
query("comment", "(display/**/:/**/flex)", true);
query("font-host-independent", '(font-family:"Example Family",sans-serif)', true);
query("font-invalid", '(font-family:"Example Family" sans-serif)', false);
query("font-trailing-comma", "(font-family:serif,)", false);
query("numeric", "(color:rgb(calc(120 + 8) 0 0))", true);
query("numeric-invalid", "(width:calc(2px + 3deg))", false);
query("color", "(color:oklch(.5 .05 270))", true);
query("color-invalid", "(color:rgb(1 2))", false);
query("custom", "(--theme: {color:red})", true);
query("var", "(width:var(--width))", true);
query("var-fallback", "(width:var(--width,calc(2px + 3px)))", true);
query("var-empty-fallback", "(width:var(--width,))", true);
query("var-invalid-name", "(width:var(width))", false);
query("var-invalid-extra", "(width:var(--width 3px))", false);
query("unknown-var-property", "(future-layout:var(--width))", false);
query("not", "not (display:future-layout)", true, "types/supports-condition");
query("not-false", "not (display:flex)", false);
query("and", "(display:flex) and (width:37px)", true, "types/supports-condition");
query("and-false", "(display:flex) and (future-layout:on)", false);
query("or", "(display:future-layout) or (width:37px)", true);
query("or-false", "(future-layout:on) or (display:future-layout)", false);
query("nested", "((display:flex) and (width:37px))", true, "types/supports-in-parens");
query("grouped-not", "(not (display:future-layout))", true);
query("grouped-mixed", "((display:flex) or (display:grid)) and (width:37px)", true);
query("mixed-invalid", "(display:flex) or (display:grid) and (width:37px)", false);
query("trailing-invalid", "(display:flex) and", false);
query("not-chain-invalid", "not (display:none) and (width:37px)", false);
query(
  "future-function",
  "future-function(any tokens)",
  false,
  "types/general-enclosed"
);
query("future-group", "(future tokens)", false, "types/general-enclosed");
query("future-negation", "not future-function(nested(tokens))", true);
query("empty-future", "not future-function()", true);
query("feature", "(color:color(srgb 1 0 0))", true, "types/supports-feature");
query("selector", "selector(main > .card)", true, "types/supports-selector-fn");
query("selector-combine", "selector(.card) and (display:flex)", true);
query("selector-id", "selector(#target)", true);
query("selector-universal", "selector(*)", true);
query("selector-state", "selector(.card:hover)", true);
query("selector-structural", "selector(.card:nth-child(2n + 1))", false);
query("selector-where", "selector(:where(.card,#target))", true);
query("selector-is", "selector(:is(.card,#target))", false);
query("selector-not", "selector(:not(.disabled))", false);
query("selector-presence", "selector([role])", true);
query("selector-attribute", 'selector([role="button" i])', true);
query("selector-prefix", 'selector([class^="card"])', true);
query("selector-backdrop", "selector(dialog::backdrop)", true);
query("selector-unknown-pseudo", "selector(:future-state)", false);
query("selector-unknown-nested", "selector(:where(.card,:future-state))", false);
query("selector-list", "selector(.card,#target)", false);
query("selector-trailing-comma", "selector(.card,)", false);
query("selector-trailing-child", "selector(.card >)", false);
query("selector-leading-child", "selector(> .card)", false);
query("selector-repeated-child", "selector(main > > .card)", false);
query("selector-sibling-unimplemented", "selector(.card + .card)", false);
query("selector-invalid-class", "selector(.123)", false);
query("selector-invalid-attribute", "selector([role==button])", false);
query("selector-invalid-nth", "selector(:nth-child(2n +))", false);
query("selector-nested-pseudo-element", "selector(:is(::backdrop))", false);
query("selector-unsupported-pseudo-element", "selector(::before)", false);

cases.push(
  [
    "supports-media-nested",
    "atrules/@supports",
    "@media (min-width:800px){@supports (display:flex){#target{width:37px}}}",
    { width: 37 },
    "sheet"
  ],
  [
    "supports-nested-media",
    "atrules/@supports",
    "#target{width:3px}@supports (display:flex){@media (max-width:400px){#target{width:37px}}}",
    { width: 3 },
    "sheet"
  ],
  [
    "supports-nested-false",
    "atrules/@supports",
    "#target{width:3px}@supports (display:future-layout){@supports (display:flex){#target{width:37px}}}",
    { width: 3 },
    "sheet"
  ],
  [
    "supports-resume-after-group",
    "atrules/@supports",
    "@supports (display:future-layout){#target{width:3px}}#target{width:37px}",
    { width: 37 },
    "sheet"
  ]
);
