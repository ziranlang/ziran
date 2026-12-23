// The style sheets of a page as its scripts see them: document.styleSheets, the text of
// every kind of rule, insertRule and deleteRule, sheets that a script makes, media lists
// and matchMedia.
import { print } from "ziran";

const SHEET =
  "#p { color: red; margin: 1px 2px !important }\n@media screen and (min-width:10px) { #p { top: 5px } .m > .n, .o{left:1px;bogus:2;color:notacolor} }\n@font-face { font-family: 'My Font'; src: url(a.woff2) format(\"woff2\") }\n@keyframes spin { from { opacity: 0 } to { opacity: 1; } }\n@supports (display: grid) { .s { color: blue } }\n@layer base, extra;\n@layer base { .l { color: green } }\n@container box (min-width: 5px) { .c { left: 1px } }\n@property --my { syntax: '<length>'; inherits: false; initial-value: 3px }\n.out { color: red; .in { left: 1px } &:hover { top: 1px } }\n@page { margin: 1cm }\nA:HOVER::before , a[HREF=x]{ content: 'x' }\n.empty {}\n@bogus x { a {} }\n.bad:nope { color: red }\n@counter-style thumbs { system: cyclic; symbols: \"a\"; suffix: \" \" }";

const TESTS = [
  "document.styleSheets.length + ' ' + String(document.styleSheets) + ' ' + (document.styleSheets === document.styleSheets) + ' ' + (document.styleSheets[1] === s.sheet) + ' ' + (document.styleSheets.item(1) === s.sheet) + ' ' + document.styleSheets.item(9)",
  "[String(t), t.type, t.href, t.title, t.disabled, String(t.media), t.media.length, t.ownerNode === s, t.parentStyleSheet, t.ownerRule].join('|')",
  "[t instanceof CSSStyleSheet, t instanceof StyleSheet, t.cssRules instanceof CSSRuleList, t.cssRules === t.cssRules, t.rules === t.cssRules, t.media instanceof MediaList, document.styleSheets instanceof StyleSheetList].join()",
  "[...t.cssRules].map(r => r.constructor.name + ' ' + r.type).join()",
  "[...t.cssRules].map(r => r.cssText).join('\\n')",
  "t.cssRules.length + '|' + t.cssRules.item(0).selectorText + '|' + t.cssRules[0].style.color + '|' + t.cssRules[0].style.cssText + '|' + (t.cssRules[0] === t.cssRules[0]) + '|' + (t.cssRules[0].style === t.cssRules[0].style)",
  "[String(t.cssRules[0]), String(t.cssRules), t.cssRules[0].parentStyleSheet === t, t.cssRules[0].parentRule, t.cssRules[0].style.parentRule === t.cssRules[0], String(t.cssRules[99]), t.cssRules.item(99)].join('|')",
  "const m = t.cssRules[1]; [m.conditionText, m.media.mediaText, m.media.length, m.cssRules.length, m.cssRules[0].parentRule === m, m.cssRules[0].cssText].join('|')",
  "t.insertRule('.a { color: rgb(1, 2, 3) }') + '|' + t.cssRules.length + '|' + t.cssRules[0].selectorText",
  "t.insertRule('#p { left: 7px }', t.cssRules.length) + '|' + t.cssRules.length + '|' + getComputedStyle(p).left",
  "t.insertRule('#p { left: 7px }', t.cssRules.length); t.deleteRule(t.cssRules.length - 1); getComputedStyle(p).left",
  "t.insertRule('.b{}', 99)",
  "t.insertRule('.b{}', -1)",
  "t.insertRule('')",
  "t.insertRule('.b{} .c{}')",
  "t.insertRule('.b{')",
  "t.insertRule('$$$')",
  "t.insertRule('.b:bogus{}')",
  "t.insertRule('@import url(x.css);', 3)",
  "t.insertRule('@media print { .x { color: red } .y { top: 1px } }') + '|' + t.cssRules[0].cssText",
  "t.insertRule()",
  "t.deleteRule(99)",
  "t.deleteRule()",
  "t.deleteRule(0) + '|' + t.cssRules.length",
  "t.addRule('.z', 'color: red') + '|' + t.cssRules[t.cssRules.length - 1].cssText + '|' + t.removeRule(0)",
  "t.cssRules[0].style.color = 'rgb(9, 8, 7)'; getComputedStyle(p).color + '|' + t.cssRules[0].cssText",
  "t.cssRules[0].style.setProperty('left', '3px', 'important'); getComputedStyle(p).left + '|' + t.cssRules[0].cssText",
  "t.cssRules[0].selectorText = 'i'; getComputedStyle(p).color + '|' + t.cssRules[0].cssText",
  "t.cssRules[0].selectorText = '$'; t.cssRules[0].selectorText",
  "t.cssRules[0].style = 'top: 4px'; t.cssRules[0].cssText",
  "t.cssRules[0].cssText = 'x{}'; t.cssRules[0].cssText",
  "t.disabled = true; getComputedStyle(p).color + '|' + s.disabled",
  "s.disabled = true; getComputedStyle(p).color + '|' + t.disabled",
  "const old = t; s.textContent = '#p { left: 9px }'; (s.sheet === old) + '|' + s.sheet.cssRules.length + '|' + getComputedStyle(p).left + '|' + old.ownerNode + '|' + old.cssRules.length",
  "t.insertRule('#p { left: 5px }', 3); s.append('#p { top: 9px }'); s.sheet.cssRules.length + getComputedStyle(p).left",
  "s.remove(); s.sheet + '|' + t.ownerNode + '|' + document.styleSheets.length",
  "const d = document.createElement('style'); d.textContent = 'a{}'; d.sheet + '|' + document.createElement('link').sheet",
  "s.media = 'print'; [t.media.mediaText, s.sheet.media.mediaText, getComputedStyle(p).color].join('|')",
  "s.sheet.media.mediaText = 'screen and (min-width: 1px), print'; const M = s.sheet.media; [M.mediaText, M.length, M[0], M.item(1), M.item(5), String(M[5]), s.media].join('|')",
  "const M = s.sheet.media; M.appendMedium('print'); M.appendMedium('screen'); M.appendMedium('print'); M.deleteMedium('print'); [M.mediaText, M.length, [...M].join()].join('|')",
  "s.sheet.media.deleteMedium('tv')",
  "const c = new CSSStyleSheet(); c.replaceSync('#p { left: 2px } .q { top: 1px }'); document.adoptedStyleSheets = [c]; const v = getComputedStyle(p).left; document.adoptedStyleSheets = []; [v, getComputedStyle(p).left, c.cssRules.length, c.ownerNode, document.styleSheets.length].join('|')",
  "const c = new CSSStyleSheet({ media: 'print', disabled: true }); [c.media.mediaText, c.disabled, c.href, c.title, c.type, c.cssRules.length].join('|')",
  "const c = new CSSStyleSheet(); c.replace('#p{}') instanceof Promise",
  "t.replaceSync('a{}')",
  "document.adoptedStyleSheets.length + '|' + Array.isArray(document.adoptedStyleSheets) + '|' + document.adoptedStyleSheets.constructor.name",
  "document.adoptedStyleSheets = [t]",
  "document.adoptedStyleSheets = 5",
  "const c = new CSSStyleSheet(); document.adoptedStyleSheets.push(c); c.insertRule('#p { left: 6px }'); const v = getComputedStyle(p).left; document.adoptedStyleSheets.pop(); v + getComputedStyle(p).left",
  "const c = new CSSStyleSheet(); c.replaceSync('b { left: 8px }'); const e = document.createElement('div'); document.body.append(e); const h = e.attachShadow({ mode: 'open' }); h.innerHTML = '<b></b><style>b{top:1px}</style>'; h.adoptedStyleSheets = [c]; getComputedStyle(h.firstChild).left + h.styleSheets.length + h.adoptedStyleSheets.length",
  "new StyleSheet()",
  "new CSSRule()",
  "[CSSRule.STYLE_RULE, CSSRule.MEDIA_RULE, CSSRule.KEYFRAMES_RULE, t.cssRules[0].STYLE_RULE, CSSRule.SUPPORTS_RULE, CSSRule.NAMESPACE_RULE].join()",
  "Object.keys(t.cssRules).join() + '|' + (0 in t.cssRules) + (99 in t.cssRules) + ('length' in t.cssRules) + ('insertRule' in t)",
  "Array.from(document.styleSheets).map(x => x.cssRules.length).join()",
  "for (const r of t.cssRules) { if (r.type === 1) { r.style.top = '1px'; break; } }; t.cssRules[0].style.top",
  "const k = [...t.cssRules].find(r => r.type === 7); [k.name, k.cssRules.length, k.cssRules[0].keyText, k.cssRules[1].keyText, k.cssRules[0].style.opacity, k.findRule('0%') === k.cssRules[0], k.findRule('from') === k.cssRules[0], String(k.findRule('5%')), k[0] === k.cssRules[0], k.length].join('|')",
  "const k = [...t.cssRules].find(r => r.type === 7); k.appendRule('50% { opacity: .5 }'); k.name = 'other'; k.deleteRule('to'); k.cssText",
  "const f = [...t.cssRules].find(r => r.type === 5); f.style.fontFamily + '|' + f.style.getPropertyValue('src') + '|' + f.style.length",
  "const u = [...t.cssRules].find(r => r.type === 12); [u.conditionText, u.cssRules.length, u.insertRule('.n{top:1px}', 0), u.cssRules.length, u.cssText].join('|')",
  "const m = t.cssRules[1]; m.deleteRule(0); m.cssText",
  "const m = t.cssRules[1]; m.media.mediaText = 'print'; m.cssText + getComputedStyle(p).top",
  "const m = t.cssRules[1]; m.insertRule('#p { left: 4px }'); getComputedStyle(p).left",
  "const n = [...t.cssRules].find(r => r.selectorText === '.out'); [n.cssRules.length, n.cssRules[0].selectorText, n.cssRules[0].cssText, n.cssText].join('|')",
  "[...t.cssRules].filter(r => r.type === 0).map(r => r.constructor.name + ' ' + (r.name || r.nameText || (r.nameList && r.nameList.join('+')) || r.conditionText)).join()"
];

const RULES = [
  "DIV > P+SPAN ~ a  b,*{}",
  "li:nth-child( ODD ),li:nth-child(even),li:nth-child(2N + 1),li:nth-child(-n+3),li:nth-child(5),li:nth-last-of-type( n ){}",
  ":nth-child(2n+1 of .A , b){}",
  "a:NOT(.B , #C):IS( x>y , z )::After{}",
  "a::before,a:before,a:first-line{}",
  "[ Data-X ~= foo i ] , [a|='b\"c'],[x]{}",
  ".A\\:b #D-1{}",
  "*.x,*|a,|b{}",
  "input::placeholder,::-webkit-scrollbar,::selection{}",
  ":host(.a) b,:host,::slotted(x){}",
  ":root{--x:  1px ;--Y:a  b}",
  "a{color:RED;COLOR:Blue !IMPORTANT;}",
  "a{;;color:red;;}",
  "a{color:red;color:var(--x)}",
  "a{margin:1px;margin-top:2px}",
  "a{b{c:d}}",
  ".a{color:red;> .b{top:1px} + c{left:1px} .d &{top:2px} &.e,f{top:3px} @media print{top:9px} top:5px}",
  ".a{.b{.c{top:1px}}}",
  "@media all{a{}}",
  "@media{a{}}",
  "@media ALL AND (MIN-WIDTH:1PX){a{}}",
  "@media not print,only screen and (orientation:landscape){a{}}",
  "@media (width>=600px) and (400px<=height<900px){a{}}",
  "@media (min-aspect-ratio:16/9) or (not (color)){a{}}",
  "@media bogus stuff $,print{a{}}",
  "@media (min-width:1px){@media print{a{top:1px} b{top:2px}} c{}}",
  "@media print{}",
  "@media (prefers-color-scheme:DARK){a{}}",
  "@supports (display:grid) and (not (color:red)){a{}}",
  "@supports  not  ( a:b ) {a{}}",
  "@supports selector(a>b){a{}}",
  "@SUPPORTS (top:1px){}",
  "@import 'x.css';",
  "@import url(x.css) print;",
  "@import url('y.css') layer(a) supports(display:grid) screen and (min-width:1px);",
  "@import 'z' layer;",
  "@namespace svg url(http://x.y/);",
  "@namespace 'http://x.y/';",
  "@layer a.b , c;",
  "@layer;",
  "@layer{a{}}",
  "@layer a.b{a{}}",
  "@layer a,b{a{}}",
  "@font-face{font-family:x;src:url(a),local('b');font-display:swap;unicode-range:U+0025-00FF, u+4??;bogus:1;font-weight:100 900}",
  "@keyframes 'a b'{FROM{top:0}50.5% , to{top:1px!important;left:2px}}",
  "@-webkit-keyframes x{0%{}}",
  "@keyframes none{}",
  "@keyframes x{bad{top:1px} 30%{animation-timing-function:ease-in;top:1px}}",
  "@page{size:A4 landscape;margin:1cm}",
  "@page :First{margin:0}",
  "@page a:left{margin:0}",
  "@container (width>400px){a{}}",
  "@container a not (width>400px){a{}}",
  "@container style(--x:1){a{}}",
  "@property --a{syntax:'*';inherits:true}",
  "@property a{syntax:'*';inherits:true}",
  "@property --b{inherits:true}",
  "@counter-style c{system:fixed 3;symbols:A B;range:1 infinite;prefix:'(';bogus:1}",
  "@counter-style decimal{}",
  "@scope (.a) to (.b){c{}}",
  "@scope{c{}}",
  "@starting-style{a{top:1px}}",
  "@font-palette-values --p{font-family:x;base-palette:1}",
  "@view-transition{navigation:auto}",
  "@charset 'utf-8';",
  "@bogus;",
  "@position-try --t{top:1px}",
  "a{} <!-- b{} -->",
  "/* x */ a /* y */ b {/* z */ top /**/:1px/* w */}",
  "a{top:1px;/*;*/left:2px}",
  "a{content:'}'} b{}",
  "a{background:url(x;y)}",
  "}a{}",
  "a{top:1px",
  "a",
  "{}",
  "a,{}",
  ",a{}",
  "a >{}",
  "> a{}",
  "a b >c{}",
  "a{top:1px}}b{}"
];

const MORE = [
  "const m = t.cssRules[0]; m.insertRule('a{}', 9)",
  "t.cssRules[0].insertRule('')",
  "t.cssRules[0].insertRule('@import \"x\";')",
  "t.cssRules[0].deleteRule(5)",
  "t.cssRules[0].insertRule('a{}', 1) + t.cssRules[0].cssText",
  "const m = matchMedia('(MIN-WIDTH:1px)'); [String(m), m.media, m.matches, m.onchange, typeof m.addListener, typeof m.removeListener, typeof m.addEventListener, m instanceof MediaQueryList, m instanceof EventTarget].join('|')",
  "matchMedia('screen and (max-width:0px) , bogus $').media",
  "matchMedia('').media + '|' + matchMedia('').matches",
  "matchMedia()",
  "matchMedia('ALL').media",
  "const m = matchMedia('print'); m.addEventListener('change', () => {}); m.addListener(() => {}); m.removeListener(() => {}); m.onchange = null; let n = 0; m.onchange = () => n++; m.dispatchEvent(new Event('change')); n",
  "new MediaQueryList()",
  "[t.cssRules[0].media.toString(), t.cssRules[0].media.mediaText].join()",
  "Object.getPrototypeOf(CSSStyleRule).name + Object.getPrototypeOf(CSSMediaRule).name + Object.getPrototypeOf(CSSConditionRule).name + Object.getPrototypeOf(CSSGroupingRule).name + Object.getPrototypeOf(CSSStyleSheet).name + Object.getPrototypeOf(CSSKeyframesRule).name + Object.getPrototypeOf(CSSLayerBlockRule).name + Object.getPrototypeOf(CSSContainerRule).name + Object.getPrototypeOf(CSSSupportsRule).name + Object.getPrototypeOf(CSSPageRule).name + Object.getPrototypeOf(CSSStartingStyleRule).name + Object.getPrototypeOf(CSSScopeRule).name",
  "[String(t.cssRules[0].cssRules), t.cssRules[1].cssRules.length, t.cssRules[1].insertRule('b{top:1px}'), t.cssRules[1].cssText].join('|')",
  "const w = document.createElement('link'); w.disabled = true; w.outerHTML + w.disabled + w.sheet",
  "const e = document.createElement('style'); e.title = 'T'; e.media = 'print'; e.textContent = 'a{}'; document.head.append(e); [e.sheet.title, e.sheet.media, e.disabled].join('|')"
];

const READ =
  "window.readRules = (css) => { const s = document.getElementById('s'); s.textContent = css; return [...s.sheet.cssRules].map(r => r.constructor.name + ': ' + r.cssText).join('\\n   '); }; window.readMore = () => [...document.getElementById('s').sheet.cssRules].map(r => ['conditionText', 'containerName', 'containerQuery', 'name', 'keyText', 'href', 'layerName', 'supportsText', 'namespaceURI', 'prefix', 'selectorText', 'start', 'end', 'syntax', 'inherits', 'initialValue', 'system', 'symbols', 'nameList'].filter(n => n in r).map(n => n + '=' + r[n]).join(' ')).join('\\n   ');";

function run(code: string) {
  const script = document.createElement("script");
  script.textContent = code;
  document.head.append(script);
}

function test(text: string, sheet: string) {
  const page: any = window;
  document.head.innerHTML =
    "<style>html,body{margin:0;color:black;font:16px serif}</style><style id=s></style>";
  document.body.innerHTML = "<div id=p style='position:relative'><i>x</i></div>";
  (document.getElementById("s") as HTMLElement).textContent = sheet;
  const at = text.lastIndexOf("; ");
  const code =
    at < 0 || text.startsWith("[")
      ? "return " + text
      : text.slice(0, at) + "; return " + text.slice(at + 2);
  page.got = "nothing";
  run(
    "window.got = (function () { const s = document.getElementById('s'), t = s.sheet, p = document.getElementById('p'); try { " +
      code +
      "; } catch (e) { return e.name + ': ' + e.message; } })();"
  );
  print(text + " => " + String(page.got));
}

export function main() {
  const page: any = window;
  for (const text of TESTS) {
    test(text, SHEET);
  }
  document.head.innerHTML = "<style id=s></style>";
  run(READ);
  for (const css of RULES) {
    page.css = css;
    run(
      "try { window.got = window.readRules(window.css); if (/^@/.test(window.css)) window.got += '\\n   . ' + window.readMore(); } catch (e) { window.got = String(e); }"
    );
    print(css + "\n   " + String(page.got));
  }
  for (const text of MORE) {
    test(text, "@media print { x {} } y { left: 1px }");
  }
}
