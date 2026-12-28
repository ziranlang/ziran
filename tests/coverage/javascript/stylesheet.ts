import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Construct each rule in a fresh sheet. Changes to a live list or declaration
// must be reflected by the rule that owns it.
function sheet(css: string) {
  return `const s=new CSSStyleSheet();s.replaceSync(${JSON.stringify(css)});`;
}

type Browser = ReturnType<typeof browserProbes>;

export function stylesheet(p: Probes) {
  const browser = browserProbes(p);
  ruleDescriptors(browser);
  ruleInterfaces(browser);
  importedSheet(browser);
}

function ruleDescriptors({ run }: Browser) {
  const position =
    sheet("@position-try --edge {}") +
    "const rule=s.cssRules[0] as CSSPositionTryRule;";
  const page = sheet("@page :first {}") + "const rule=s.cssRules[0] as CSSPageRule;";
  for (const [name, setup] of [
    ["CSSPositionTryRule", position],
    ["CSSPageRule", page]
  ]) {
    run(
      name,
      setup +
        `print(rule instanceof ${name},rule instanceof CSSRule,rule.parentStyleSheet===s);`
    );
    run(
      name + ".prototype",
      setup +
        `print(Object.getPrototypeOf(rule)===${name}.prototype,${name}.prototype.constructor===${name});`
    );
    run(
      name + ".style",
      setup +
        `const d=rule.style;d.marginTop='3px';print(d===rule.style,d.parentRule===rule,rule.cssText.includes('margin-top: 3px'));d.removeProperty('margin-top');print(rule.style.marginTop);`
    );
  }
  run(
    "CSSPositionTryRule.name",
    position + `print(rule.name,Reflect.set(rule,'name','--other'),rule.name);`
  );
  run(
    "CSSPageRule.selectorText",
    page +
      `print(rule.selectorText);rule.selectorText=':left';print(rule.selectorText,rule.cssText.includes(':left'));`
  );
  const margin = "margin margin-top margin-bottom margin-left margin-right";
  const positions = [
    margin,
    "margin-block margin-inline margin-block-end margin-block-start margin-inline-end margin-inline-start",
    "inset inset-block inset-inline inset-block-end inset-block-start inset-inline-end inset-inline-start",
    "bottom top left right width height inline-size block-size",
    "min-width min-height min-inline-size min-block-size max-width max-height max-inline-size max-block-size",
    "align-self justify-self place-self position-anchor position-area"
  ].join(" ");
  // Chromium exposes page.style as CSSStyleDeclaration. Exercise its page
  // descriptors without claiming a distinct CSSPageDescriptors constructor.
  for (const [name, body, keys] of [
    ["CSSPositionTryDescriptors", position, positions],
    ["CSSPageDescriptors", page, margin + " size"]
  ]) {
    const setup = body + "const d=rule.style;";
    if (name === "CSSPositionTryDescriptors") {
      run(
        name,
        setup +
          `print(d instanceof ${name},d instanceof CSSStyleDeclaration,document.body.style instanceof ${name});`
      );
      run(
        name + ".prototype",
        setup +
          `print(Object.getPrototypeOf(d)===${name}.prototype,Object.getPrototypeOf(${name}.prototype)===CSSStyleDeclaration.prototype);`
      );
    }
    // The dashed and camelCase names must read and clear the same value.
    for (const css of keys.split(" ")) {
      const alias = css.replace(/-([a-z])/g, (_, c: string) => c.toUpperCase());
      const value =
        css === "position-anchor"
          ? "--card"
          : css === "position-area"
            ? "top"
            : css === "size"
              ? "A4"
              : css.endsWith("-self")
                ? "center"
                : "12px";
      for (const key of new Set([css, alias])) {
        run(
          name + "." + key,
          setup +
            `print(d['${key}']==='');d['${key}']='${value}';print(d['${key}'],d.getPropertyValue('${css}'),d.${alias});print(d.removeProperty('${css}'),d['${key}']==='');`
        );
      }
    }
  }
}

function ruleInterfaces({ run, group }: Browser) {
  const rules: Record<string, [string, string]> = {
    CSSContainerRule: [
      "@container card (width > 100px) {p {color:red}}",
      "containerName containerQuery"
    ],
    CSSCounterStyleRule: [
      '@counter-style tokens {system: cyclic; symbols: "a" "b"; negative: "-"; prefix: "["; suffix: "]"; range: 1 9; pad: 2 "0"; speak-as: numbers; fallback: decimal;}',
      "name system symbols negative prefix suffix range pad speakAs fallback"
    ],
    CSSFontFaceRule: ["@font-face {font-family: Sample; src: local(Sample)}", ""],
    CSSFontFeatureValuesRule: [
      "@font-feature-values Sample { @styleset { demo: 1; } }",
      "fontFamily"
    ],
    CSSFontPaletteValuesRule: [
      "@font-palette-values --warm {font-family: Sample; base-palette: dark; override-colors: 1 red, 2 blue}",
      "name fontFamily basePalette overrideColors"
    ],
    CSSKeyframesRule: ["@keyframes fade {from { opacity:0 } to { opacity:1 }}", ""],
    CSSLayerBlockRule: ["@layer figure.caption { p {color:blue} }", "name"],
    CSSLayerStatementRule: ["@layer reset, article.body, theme;", ""],
    CSSNamespaceRule: [
      '@namespace svg url("http://www.w3.org/2000/svg");',
      "namespaceURI prefix"
    ],
    CSSPropertyRule: [
      '@property --len {syntax: "<length>"; inherits: false; initial-value: 7px}',
      "name syntax inherits initialValue"
    ],
    CSSScopeRule: ["@scope (.article) to (.aside) {p {height:4px}}", "start end"],
    CSSStartingStyleRule: ["@starting-style { div {opacity:0} }", ""],
    CSSSupportsRule: ["@supports (display:grid) {main {display:grid}}", ""],
    CSSViewTransitionRule: [
      "@view-transition {navigation:auto;types: slide zoom;}",
      "navigation"
    ]
  };
  const setup = (name: string) =>
    sheet(rules[name][0]) + `const r=s.cssRules[0] as ${name};`;
  function identity(name: string, body: string) {
    run(
      name,
      body + `print(r instanceof ${name},r instanceof CSSRule,r.parentStyleSheet===s);`
    );
    run(
      name + ".prototype",
      body +
        `print(Object.getPrototypeOf(r)===${name}.prototype,${name}.prototype.constructor===${name});`
    );
  }
  for (const [name, [, fields]] of Object.entries(rules)) {
    const pre = setup(name);
    identity(name, pre);
    for (const key of fields.split(" ").filter(Boolean)) {
      run(name + "." + key, pre + `print(r.${key});`);
    }
  }
  run(
    "CSSCounterStyleRule.additiveSymbols",
    sheet('@counter-style marks {system: additive; additive-symbols: 5 "v", 1 "i";}') +
      "const r=s.cssRules[0] as CSSCounterStyleRule;print(r.additiveSymbols);"
  );
  run(
    "CSSFontFaceRule.style",
    setup("CSSFontFaceRule") +
      `print(r.style.getPropertyValue('font-family'),r.style===r.style);r.style.setProperty('font-weight','700');print(r.style.getPropertyValue('font-weight'));`
  );
  run(
    "CSSLayerStatementRule.nameList",
    setup("CSSLayerStatementRule") + `print(r.nameList.length,r.nameList.join('|'));`
  );
  run(
    "CSSViewTransitionRule.types",
    setup("CSSViewTransitionRule") + `print(r.types.length,r.types.join('|'));`
  );
  group("CSSKeyframesRule", setup("CSSKeyframesRule"), {
    "[Symbol.iterator]": `const it=r[Symbol.iterator]();print(it.next().value===r.cssRules[0],it.next().value===r.cssRules[1],it.next().done);`,
    appendRule: `r.appendRule('50% {opacity:0.5}');print(r.length,(r.cssRules[2] as CSSKeyframeRule).keyText,(r.cssRules[2] as CSSKeyframeRule).style.opacity);`,
    cssRules: `const l=r.cssRules;print(l.length,l===r.cssRules);r.deleteRule('to');print(l.length);`,
    deleteRule: `r.deleteRule('from');print(r.length,(r.cssRules[0] as CSSKeyframeRule).keyText);r.deleteRule('50%');print(r.length);`,
    findRule: `print(r.findRule('0%')===r.cssRules[0],r.findRule('50%')===null);`,
    length: `print(r.length);r.appendRule('45% {color:red}');print(r.length);`,
    name: `print(r.name);r.name='blink';print(r.name,r.cssText.includes('blink'));`
  });
  const keyframe =
    sheet(rules.CSSKeyframesRule[0]) +
    `const r=(s.cssRules[0] as CSSKeyframesRule).cssRules[0] as CSSKeyframeRule;`;
  identity("CSSKeyframeRule", keyframe);
  group("CSSKeyframeRule", keyframe, {
    keyText: `print(r.keyText);r.keyText='50%';print(r.keyText);`,
    style: `const a=r.style;print(a.opacity);a.opacity='0.5';print(r.style.opacity,a.parentRule===r);`
  });
  const nested =
    sheet("p { color: red; & b {height:3px} width: 4px; }") +
    `const r=(s.cssRules[0] as CSSStyleRule).cssRules[1] as CSSNestedDeclarations;`;
  identity("CSSNestedDeclarations", nested);
  run(
    "CSSNestedDeclarations.style",
    nested +
      `print(r.style.width,r.style===r.style);r.style.width='9px';print(r.style.getPropertyValue('width'));`
  );
}

// Rule metadata is synchronous. Only the imported sheet needs the load event.
function importedSheet({ run }: Browser) {
  const setup = `const node=document.createElement('style');
 const href='data:text/css,p%7Bwidth%3A5px%7D';
 node.textContent='@import url("'+href+'") layer(example) supports(display: grid) screen;';`;
  const rule = `const s=node.sheet!;const r=s.cssRules[0] as CSSImportRule;`;
  const attach = `document.head.appendChild(node);`;
  const load = `const loaded=new Promise<void>((resolve,reject)=>{
    const timer=setTimeout(()=>reject(Error('stylesheet load timed out')),3000);
    node.onload=()=>{clearTimeout(timer);resolve();};
    node.onerror=()=>{clearTimeout(timer);reject(Error('stylesheet load failed'));};
  });${attach}await loaded;`;
  for (const [key, body] of Object.entries({
    "": `print(r instanceof CSSImportRule,r instanceof CSSRule,r.parentStyleSheet===s);`,
    ".prototype": `print(Object.getPrototypeOf(r)===CSSImportRule.prototype,CSSImportRule.prototype.constructor===CSSImportRule);`,
    ".href": `print(r.href,r.href===href);`,
    ".layerName": `print(r.layerName,Reflect.set(r,'layerName','changed'),r.layerName);`,
    ".media": `const list=r.media;print(list.mediaText,list===r.media);list.appendMedium('print');print(r.media.mediaText);`,
    ".styleSheet": `const nested=r.styleSheet!;print(nested instanceof CSSStyleSheet,nested.ownerRule===r,nested.parentStyleSheet===s,nested.href===href);`,
    ".supportsText": `print(r.supportsText,Reflect.set(r,'supportsText','unknown'));`
  })) {
    const wait = key === ".styleSheet";
    run("CSSImportRule" + key, setup + (wait ? load : attach) + rule + body, wait);
  }
}
