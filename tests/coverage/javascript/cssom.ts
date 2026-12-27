import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Use only inline sheets, fixed values and stable media queries. The sheet
// and its live rule lists are observed in a new document for each program.
export function cssom(p: Probes) {
  const { run, group } = browserProbes(p);
  const sheet = `const node=document.createElement("style");node.title="main";node.media="screen, print";
    node.textContent=".a { color: red } @media screen { b { height: 12px } }";
    document.head.appendChild(node);const sheet=node.sheet!,list=sheet.cssRules;`;
  const rule = sheet + "const r=list[0] as CSSStyleRule;";
  const media = sheet + "const r=list[1] as CSSMediaRule;";
  const style = rule + 'const s=r.style;s.setProperty("width","4px","important");';
  for (const [type, setup, value] of [
    ["StyleSheet", sheet, "sheet"],
    ["CSSStyleSheet", sheet, "sheet"],
    ["StyleSheetList", sheet, "document.styleSheets"],
    ["CSSRuleList", sheet, "list"],
    ["CSSRule", rule, "r"],
    ["CSSStyleRule", rule, "r"],
    ["CSSGroupingRule", media, "r"],
    ["CSSConditionRule", media, "r"],
    ["CSSMediaRule", media, "r"],
    ["MediaList", sheet, "sheet.media"],
    ["CSSStyleDeclaration", style, "s"],
    ["MediaQueryList", 'const query=window.matchMedia("all");', "query"],
    ["MediaQueryListEvent", 'const e=new MediaQueryListEvent("change");', "e"]
  ]) {
    run(
      type,
      setup + `print(${value} instanceof ${type},document.body instanceof ${type});`
    );
    run(
      type + ".prototype",
      setup + `print(${type}.prototype.isPrototypeOf(${value}));`
    );
  }
  group("StyleSheet", sheet, {
    disabled: "print(sheet.disabled);sheet.disabled=true;print(sheet.disabled);",
    href: "print(sheet.href);",
    media:
      'print(sheet.media.mediaText);node.media="speech";print(sheet.media.mediaText);',
    ownerNode: "print(sheet.ownerNode===node);",
    parentStyleSheet: "print(sheet.parentStyleSheet);",
    title: "print(sheet.title);",
    type: "print(sheet.type);"
  });
  group("CSSStyleSheet", sheet, {
    cssRules:
      "print(list.length,sheet.cssRules===list);sheet.deleteRule(1);print(list.length);",
    rules: "print(sheet.rules.length,sheet.rules[0]===list[0]);",
    insertRule:
      'print(sheet.insertRule("p {display:block}",1),list.length,(list[1] as CSSStyleRule).selectorText);',
    deleteRule:
      "const old=list[0];sheet.deleteRule(0);print(list.length,old.parentStyleSheet);",
    addRule:
      'print(sheet.addRule("b","height:2px",0),list.length,(list[0] as CSSStyleRule).style.height);',
    removeRule:
      "sheet.removeRule(1);print(list.length,(list[0] as CSSStyleRule).selectorText);",
    ownerRule: "print(sheet.ownerRule);"
  });
  run(
    "CSSStyleSheet.replaceSync",
    'const s=new CSSStyleSheet();s.replaceSync("div { width: 2px }");const l=s.cssRules;print(l.length);s.replaceSync("");print(l.length);'
  );
  run(
    "CSSStyleSheet.replace",
    'const s=new CSSStyleSheet();print(await s.replace("p { color: red }")===s,s.cssRules.length);',
    true
  );
  run(
    "CSSStyleSheetInit.media",
    'print(new CSSStyleSheet({media:"screen"}).media.mediaText);'
  );
  run(
    "CSSStyleSheetInit.disabled",
    "print(new CSSStyleSheet({disabled:true}).disabled);"
  );
  for (const [name, setup, key] of [
    ["CSSRuleList", sheet, "list"],
    ["StyleSheetList", sheet, "document.styleSheets"],
    ["MediaList", sheet, "sheet.media"]
  ]) {
    group(name, setup + `const items=${key};`, {
      item: "print(items.item(0)===items[0],items.item(10));",
      length: "print(items.length,items[items.length-1]!==undefined);",
      "[Symbol.iterator]":
        "const it=items[Symbol.iterator]();print(it.next().value===items[0],Array.from(items).length);"
    });
  }
  group("MediaList", sheet + "const m=sheet.media;", {
    appendMedium:
      'm.appendMedium("speech");m.appendMedium("speech");print(m.length,m.mediaText);',
    deleteMedium: 'm.deleteMedium("screen");print(m.mediaText,m.length);',
    mediaText: 'm.mediaText="speech, screen";print(m.item(0),m.item(1));',
    toString: "print(m.toString());"
  });
  group("CSSRule", media, {
    parentRule: "print(r.parentRule,r.cssRules[0].parentRule===r);",
    parentStyleSheet:
      "print(r.parentStyleSheet===sheet,r.cssRules[0].parentStyleSheet===sheet);",
    type: "print(r.type,r.cssRules[0].type);",
    cssText: "print(r.cssRules[0].cssText);"
  });
  for (const key of "CHARSET COUNTER_STYLE FONT_FACE FONT_FEATURE_VALUES IMPORT KEYFRAME KEYFRAMES MARGIN MEDIA NAMESPACE PAGE STYLE SUPPORTS".split(
    " "
  )) {
    run(`CSSRule.${key}_RULE`, rule + `print(CSSRule.${key}_RULE,r.${key}_RULE);`);
  }
  group("CSSStyleRule", rule, {
    selectorText:
      'print(r.selectorText);r.selectorText="p, span";print(r.selectorText);',
    style: 'r.style.color="blue";print(r.style.getPropertyValue("color"),r.cssText);',
    styleMap: 'print(r.styleMap.get("color")!.toString());'
  });
  group("CSSGroupingRule", media, {
    cssRules: "print(r.cssRules.length,r.cssRules[0].parentRule===r);",
    deleteRule: "const l=r.cssRules;r.deleteRule(0);print(l.length,list.length);",
    insertRule:
      'print(r.insertRule("i { width: 7px }",1),r.cssRules[1].parentRule===r);'
  });
  run(
    "CSSMediaRule.media",
    media + 'r.media.appendMedium("print");print(r.media.mediaText,r.conditionText);'
  );
  run(
    "CSSConditionRule.conditionText",
    media + 'print(r.conditionText);r.media.mediaText="print";print(r.conditionText);'
  );
  group("CSSStyleDeclarationBase", style, {
    cssText: 'print(s.cssText);s.cssText="height: 8px";print(s.length,s.height);',
    getPropertyPriority:
      'print(s.getPropertyPriority("width"),s.getPropertyPriority("color"));',
    getPropertyValue:
      'print(s.getPropertyValue("width"),s.getPropertyValue("--absent"));',
    item: "print(s.item(0),s.item(1),s.item(2));",
    length: 'print(s.length);s.removeProperty("color");print(s.length);',
    parentRule: "print(s.parentRule===r,node.style.parentRule);",
    removeProperty: 'print(s.removeProperty("width"),s.length,s.width);',
    setProperty:
      's.setProperty("--accent","orange");print(s.getPropertyValue("--accent"));'
  });
  run(
    "CSSStyleDeclaration.[Symbol.iterator]",
    style +
      "const it=s[Symbol.iterator]();print(it.next().value,it.next().value,it.next().done);"
  );
  const query =
    'const q=window.matchMedia("all"),ev=new MediaQueryListEvent("change",{matches:true,media:"screen"});let n=0;const fn=()=>n++;';
  group("MediaQueryList", query, {
    matches: 'print(q.matches,window.matchMedia("not all").matches);',
    media: "print(q.media);",
    addEventListener: 'q.addEventListener("change",fn);q.dispatchEvent(ev);print(n);',
    removeEventListener:
      'q.addEventListener("change",fn);q.dispatchEvent(ev);q.removeEventListener("change",fn);q.dispatchEvent(ev);print(n);',
    addListener: "q.addListener(fn);q.dispatchEvent(ev);print(n);",
    removeListener:
      "q.addListener(fn);q.dispatchEvent(ev);q.removeListener(fn);q.dispatchEvent(ev);print(n);",
    onchange:
      "q.onchange=fn;q.dispatchEvent(ev);q.onchange=null;q.dispatchEvent(ev);print(n);"
  });
  run(
    "MediaQueryListEventMap.change",
    query +
      'q.addEventListener("change",e=>print(e.media,e.matches));q.dispatchEvent(ev);'
  );
  for (const key of ["matches", "media"]) {
    run("MediaQueryListEvent." + key, query + `print(ev.${key});`);
    run(
      "MediaQueryListEventInit." + key,
      query + `print(new MediaQueryListEvent("change").${key},ev.${key});`
    );
  }
}
