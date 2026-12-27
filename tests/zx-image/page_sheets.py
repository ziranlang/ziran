#!/usr/bin/env python3
"""Style sheets, their rules and media lists as the scripts of a page see them."""
from js_json_adapter import compare, run

EXPECTED = r'''document.styleSheets.length + ' ' + String(document.styleSheets) + ' ' + (document.styleSheets === document.styleSheets) + ' ' + (document.styleSheets[1] === s.sheet) + ' ' + (document.styleSheets.item(1) === s.sheet) + ' ' + document.styleSheets.item(9) => 2 [object StyleSheetList] true true true null
[String(t), t.type, t.href, t.title, t.disabled, String(t.media), t.media.length, t.ownerNode === s, t.parentStyleSheet, t.ownerRule].join('|') => [object CSSStyleSheet]|text/css|||false||0|true||
[t instanceof CSSStyleSheet, t instanceof StyleSheet, t.cssRules instanceof CSSRuleList, t.cssRules === t.cssRules, t.rules === t.cssRules, t.media instanceof MediaList, document.styleSheets instanceof StyleSheetList].join() => true,true,true,true,true,true,true
[...t.cssRules].map(r => r.constructor.name + ' ' + r.type).join() => CSSStyleRule 1,CSSMediaRule 4,CSSFontFaceRule 5,CSSKeyframesRule 7,CSSSupportsRule 12,CSSLayerStatementRule 0,CSSLayerBlockRule 0,CSSContainerRule 0,CSSPropertyRule 0,CSSStyleRule 1,CSSPageRule 6,CSSStyleRule 1,CSSStyleRule 1,CSSCounterStyleRule 11
[...t.cssRules].map(r => r.cssText).join('\n') => #p { color: red; margin: 1px 2px !important; }
@media screen and (min-width: 10px) {
  #p { top: 5px; }
  .m > .n, .o { left: 1px; }
}
@font-face { font-family: "My Font"; src: url("a.woff2") format("woff2"); }
@keyframes spin { 
  0% { opacity: 0; }
  100% { opacity: 1; }
}
@supports (display: grid) {
  .s { color: blue; }
}
@layer base, extra;
@layer base {
  .l { color: green; }
}
@container box (min-width: 5px) {
  .c { left: 1px; }
}
@property --my { syntax: "<length>"; inherits: false; initial-value: 3px; }
.out {
  color: red;
  & .in { left: 1px; }
  &:hover { top: 1px; }
}
@page { margin: 1cm; }
a:hover::before, a[href="x"] { content: "x"; }
.empty { }
@counter-style thumbs { system: cyclic; symbols: "a"; suffix: " "; }
t.cssRules.length + '|' + t.cssRules.item(0).selectorText + '|' + t.cssRules[0].style.color + '|' + t.cssRules[0].style.cssText + '|' + (t.cssRules[0] === t.cssRules[0]) + '|' + (t.cssRules[0].style === t.cssRules[0].style) => 14|#p|red|color: red; margin: 1px 2px !important;|true|true
[String(t.cssRules[0]), String(t.cssRules), t.cssRules[0].parentStyleSheet === t, t.cssRules[0].parentRule, t.cssRules[0].style.parentRule === t.cssRules[0], String(t.cssRules[99]), t.cssRules.item(99)].join('|') => [object CSSStyleRule]|[object CSSRuleList]|true||true|undefined|
const m = t.cssRules[1]; [m.conditionText, m.media.mediaText, m.media.length, m.cssRules.length, m.cssRules[0].parentRule === m, m.cssRules[0].cssText].join('|') => screen and (min-width: 10px)|screen and (min-width: 10px)|1|2|true|#p { top: 5px; }
t.insertRule('.a { color: rgb(1, 2, 3) }') + '|' + t.cssRules.length + '|' + t.cssRules[0].selectorText => 0|15|.a
t.insertRule('#p { left: 7px }', t.cssRules.length) + '|' + t.cssRules.length + '|' + getComputedStyle(p).left => 14|15|7px
t.insertRule('#p { left: 7px }', t.cssRules.length); t.deleteRule(t.cssRules.length - 1); getComputedStyle(p).left => 0px
t.insertRule('.b{}', 99) => IndexSizeError: Failed to execute 'insertRule' on 'CSSStyleSheet': The index provided (99) is larger than the maximum index (14).
t.insertRule('.b{}', -1) => IndexSizeError: Failed to execute 'insertRule' on 'CSSStyleSheet': The index provided (4294967295) is larger than the maximum index (14).
t.insertRule('') => SyntaxError: Failed to execute 'insertRule' on 'CSSStyleSheet': Failed to parse the rule ''.
t.insertRule('.b{} .c{}') => SyntaxError: Failed to execute 'insertRule' on 'CSSStyleSheet': Failed to parse the rule '.b{} .c{}'.
t.insertRule('.b{') => 0
t.insertRule('$$$') => SyntaxError: Failed to execute 'insertRule' on 'CSSStyleSheet': Failed to parse the rule '$$$'.
t.insertRule('.b:bogus{}') => SyntaxError: Failed to execute 'insertRule' on 'CSSStyleSheet': Failed to parse the rule '.b:bogus{}'.
t.insertRule('@import url(x.css);', 3) => HierarchyRequestError: Failed to execute 'insertRule' on 'CSSStyleSheet': Failed to insert the rule.
t.insertRule('@media print { .x { color: red } .y { top: 1px } }') + '|' + t.cssRules[0].cssText => 0|@media print {
  .x { color: red; }
  .y { top: 1px; }
}
t.insertRule() => TypeError: Failed to execute 'insertRule' on 'CSSStyleSheet': 1 argument required, but only 0 present.
t.deleteRule(99) => IndexSizeError: Failed to execute 'deleteRule' on 'CSSStyleSheet': The index provided (99) is larger than the maximum index (13).
t.deleteRule() => TypeError: Failed to execute 'deleteRule' on 'CSSStyleSheet': 1 argument required, but only 0 present.
t.deleteRule(0) + '|' + t.cssRules.length => undefined|13
t.addRule('.z', 'color: red') + '|' + t.cssRules[t.cssRules.length - 1].cssText + '|' + t.removeRule(0) => -1|.z { color: red; }|undefined
t.cssRules[0].style.color = 'rgb(9, 8, 7)'; getComputedStyle(p).color + '|' + t.cssRules[0].cssText => rgb(9, 8, 7)|#p { color: rgb(9, 8, 7); margin: 1px 2px !important; }
t.cssRules[0].style.setProperty('left', '3px', 'important'); getComputedStyle(p).left + '|' + t.cssRules[0].cssText => 3px|#p { color: red; margin: 1px 2px !important; left: 3px !important; }
t.cssRules[0].selectorText = 'i'; getComputedStyle(p).color + '|' + t.cssRules[0].cssText => rgb(0, 0, 0)|i { color: red; margin: 1px 2px !important; }
t.cssRules[0].selectorText = '$'; t.cssRules[0].selectorText => #p
t.cssRules[0].style = 'top: 4px'; t.cssRules[0].cssText => #p { top: 4px; }
t.cssRules[0].cssText = 'x{}'; t.cssRules[0].cssText => #p { color: red; margin: 1px 2px !important; }
t.disabled = true; getComputedStyle(p).color + '|' + s.disabled => rgb(0, 0, 0)|true
s.disabled = true; getComputedStyle(p).color + '|' + t.disabled => rgb(0, 0, 0)|true
const old = t; s.textContent = '#p { left: 9px }'; (s.sheet === old) + '|' + s.sheet.cssRules.length + '|' + getComputedStyle(p).left + '|' + old.ownerNode + '|' + old.cssRules.length => false|1|9px|null|14
t.insertRule('#p { left: 5px }', 3); s.append('#p { top: 9px }'); s.sheet.cssRules.length + getComputedStyle(p).left => 150px
s.remove(); s.sheet + '|' + t.ownerNode + '|' + document.styleSheets.length => null|null|1
const d = document.createElement('style'); d.textContent = 'a{}'; d.sheet + '|' + document.createElement('link').sheet => null|null
s.media = 'print'; [t.media.mediaText, s.sheet.media.mediaText, getComputedStyle(p).color].join('|') => print|print|rgb(0, 0, 0)
s.sheet.media.mediaText = 'screen and (min-width: 1px), print'; const M = s.sheet.media; [M.mediaText, M.length, M[0], M.item(1), M.item(5), String(M[5]), s.media].join('|') => screen and (min-width: 1px), print|2|screen and (min-width: 1px)|print||undefined|
const M = s.sheet.media; M.appendMedium('print'); M.appendMedium('screen'); M.appendMedium('print'); M.deleteMedium('print'); [M.mediaText, M.length, [...M].join()].join('|') => screen|1|screen
s.sheet.media.deleteMedium('tv') => NotFoundError: Failed to execute 'deleteMedium' on 'MediaList': Failed to delete 'tv'.
const c = new CSSStyleSheet(); c.replaceSync('#p { left: 2px } .q { top: 1px }'); document.adoptedStyleSheets = [c]; const v = getComputedStyle(p).left; document.adoptedStyleSheets = []; [v, getComputedStyle(p).left, c.cssRules.length, c.ownerNode, document.styleSheets.length].join('|') => 2px|0px|2||2
const c = new CSSStyleSheet({ media: 'print', disabled: true }); [c.media.mediaText, c.disabled, c.href, c.title, c.type, c.cssRules.length].join('|') => print|true|||text/css|0
const c = new CSSStyleSheet(); c.replace('#p{}') instanceof Promise => true
t.replaceSync('a{}') => NotAllowedError: Failed to execute 'replaceSync' on 'CSSStyleSheet': Can't call replaceSync on non-constructed CSSStyleSheets.
document.adoptedStyleSheets.length + '|' + Array.isArray(document.adoptedStyleSheets) + '|' + document.adoptedStyleSheets.constructor.name => 0|true|Array
document.adoptedStyleSheets = [t] => NotAllowedError: Failed to set the 'adoptedStyleSheets' property on 'Document': Can't adopt non-constructed stylesheets.
document.adoptedStyleSheets = 5 => TypeError: Failed to set the 'adoptedStyleSheets' property on 'Document': The provided value cannot be converted to a sequence.
const c = new CSSStyleSheet(); document.adoptedStyleSheets.push(c); c.insertRule('#p { left: 6px }'); const v = getComputedStyle(p).left; document.adoptedStyleSheets.pop(); v + getComputedStyle(p).left => 6px0px
const c = new CSSStyleSheet(); c.replaceSync('b { left: 8px }'); const e = document.createElement('div'); document.body.append(e); const h = e.attachShadow({ mode: 'open' }); h.innerHTML = '<b></b><style>b{top:1px}</style>'; h.adoptedStyleSheets = [c]; getComputedStyle(h.firstChild).left + h.styleSheets.length + h.adoptedStyleSheets.length => 8px11
new StyleSheet() => TypeError: Failed to construct 'StyleSheet': Illegal constructor
new CSSRule() => TypeError: Failed to construct 'CSSRule': Illegal constructor
[CSSRule.STYLE_RULE, CSSRule.MEDIA_RULE, CSSRule.KEYFRAMES_RULE, t.cssRules[0].STYLE_RULE, CSSRule.SUPPORTS_RULE, CSSRule.NAMESPACE_RULE].join() => 1,4,7,1,12,10
Object.keys(t.cssRules).join() + '|' + (0 in t.cssRules) + (99 in t.cssRules) + ('length' in t.cssRules) + ('insertRule' in t) => 0,1,2,3,4,5,6,7,8,9,10,11,12,13|truefalsetruetrue
Array.from(document.styleSheets).map(x => x.cssRules.length).join() => 1,14
for (const r of t.cssRules) { if (r.type === 1) { r.style.top = '1px'; break; } }; t.cssRules[0].style.top => 1px
const k = [...t.cssRules].find(r => r.type === 7); [k.name, k.cssRules.length, k.cssRules[0].keyText, k.cssRules[1].keyText, k.cssRules[0].style.opacity, k.findRule('0%') === k.cssRules[0], k.findRule('from') === k.cssRules[0], String(k.findRule('5%')), k[0] === k.cssRules[0], k.length].join('|') => spin|2|0%|100%|0|true|true|null|true|2
const k = [...t.cssRules].find(r => r.type === 7); k.appendRule('50% { opacity: .5 }'); k.name = 'other'; k.deleteRule('to'); k.cssText => @keyframes other { 
  0% { opacity: 0; }
  50% { opacity: 0.5; }
}
const f = [...t.cssRules].find(r => r.type === 5); f.style.fontFamily + '|' + f.style.getPropertyValue('src') + '|' + f.style.length => "My Font"|url("a.woff2") format("woff2")|2
const u = [...t.cssRules].find(r => r.type === 12); [u.conditionText, u.cssRules.length, u.insertRule('.n{top:1px}', 0), u.cssRules.length, u.cssText].join('|') => (display: grid)|1|0|2|@supports (display: grid) {
  .n { top: 1px; }
  .s { color: blue; }
}
const m = t.cssRules[1]; m.deleteRule(0); m.cssText => @media screen and (min-width: 10px) {
  .m > .n, .o { left: 1px; }
}
const m = t.cssRules[1]; m.media.mediaText = 'print'; m.cssText + getComputedStyle(p).top => @media print {
  #p { top: 5px; }
  .m > .n, .o { left: 1px; }
}0px
const m = t.cssRules[1]; m.insertRule('#p { left: 4px }'); getComputedStyle(p).left => 4px
const n = [...t.cssRules].find(r => r.selectorText === '.out'); [n.cssRules.length, n.cssRules[0].selectorText, n.cssRules[0].cssText, n.cssText].join('|') => 2|& .in|& .in { left: 1px; }|.out {
  color: red;
  & .in { left: 1px; }
  &:hover { top: 1px; }
}
[...t.cssRules].filter(r => r.type === 0).map(r => r.constructor.name + ' ' + (r.name || r.nameText || (r.nameList && r.nameList.join('+')) || r.conditionText)).join() => CSSLayerStatementRule base+extra,CSSLayerBlockRule base,CSSContainerRule box (min-width: 5px),CSSPropertyRule --my
DIV > P+SPAN ~ a  b,*{}
   CSSStyleRule: div > p + span ~ a b, * { }
li:nth-child( ODD ),li:nth-child(even),li:nth-child(2N + 1),li:nth-child(-n+3),li:nth-child(5),li:nth-last-of-type( n ){}
   CSSStyleRule: li:nth-child(2n+1), li:nth-child(2n), li:nth-child(2n+1), li:nth-child(-n+3), li:nth-child(5), li:nth-last-of-type(n) { }
:nth-child(2n+1 of .A , b){}
   CSSStyleRule: :nth-child(2n+1 of .A, b) { }
a:NOT(.B , #C):IS( x>y , z )::After{}
   CSSStyleRule: a:not(.B, #C):is(x > y, z)::after { }
a::before,a:before,a:first-line{}
   CSSStyleRule: a::before, a::before, a::first-line { }
[ Data-X ~= foo i ] , [a|='b"c'],[x]{}
   CSSStyleRule: [data-x~="foo" i], [a|="b\"c"], [x] { }
.A\:b #D-1{}
   CSSStyleRule: .A\:b #D-1 { }
*.x,*|a,|b{}
   CSSStyleRule: .x, a, |b { }
input::placeholder,::-webkit-scrollbar,::selection{}
   CSSStyleRule: input::placeholder, ::-webkit-scrollbar, ::selection { }
:host(.a) b,:host,::slotted(x){}
   CSSStyleRule: :host(.a) b, :host, ::slotted(x) { }
:root{--x:  1px ;--Y:a  b}
   CSSStyleRule: :root { --x: 1px; --Y: a  b; }
a{color:RED;COLOR:Blue !IMPORTANT;}
   CSSStyleRule: a { color: blue !important; }
a{;;color:red;;}
   CSSStyleRule: a { color: red; }
a{color:red;color:var(--x)}
   CSSStyleRule: a { color: var(--x); }
a{margin:1px;margin-top:2px}
   CSSStyleRule: a { margin: 2px 1px 1px; }
a{b{c:d}}
   CSSStyleRule: a {
  & b { }
}
.a{color:red;> .b{top:1px} + c{left:1px} .d &{top:2px} &.e,f{top:3px} @media print{top:9px} top:5px}
   CSSStyleRule: .a {
  color: red;
  & > .b { top: 1px; }
  & + c { left: 1px; }
  .d & { top: 2px; }
  &.e, & f { top: 3px; }
  @media print {
  top: 9px;
}
  top: 5px;
}
.a{.b{.c{top:1px}}}
   CSSStyleRule: .a {
  & .b {
  & .c { top: 1px; }
}
}
@media all{a{}}
   CSSMediaRule: @media all {
  a { }
}
   . conditionText=all
@media{a{}}
   CSSMediaRule: @media  {
  a { }
}
   . conditionText=
@media ALL AND (MIN-WIDTH:1PX){a{}}
   CSSMediaRule: @media (min-width: 1px) {
  a { }
}
   . conditionText=(min-width: 1px)
@media not print,only screen and (orientation:landscape){a{}}
   CSSMediaRule: @media not print, only screen and (orientation: landscape) {
  a { }
}
   . conditionText=not print, only screen and (orientation: landscape)
@media (width>=600px) and (400px<=height<900px){a{}}
   CSSMediaRule: @media (width >= 600px) and (400px <= height < 900px) {
  a { }
}
   . conditionText=(width >= 600px) and (400px <= height < 900px)
@media (min-aspect-ratio:16/9) or (not (color)){a{}}
   CSSMediaRule: @media (min-aspect-ratio: 16 / 9) or (not (color)) {
  a { }
}
   . conditionText=(min-aspect-ratio: 16 / 9) or (not (color))
@media bogus stuff $,print{a{}}
   CSSMediaRule: @media not all, print {
  a { }
}
   . conditionText=not all, print
@media (min-width:1px){@media print{a{top:1px} b{top:2px}} c{}}
   CSSMediaRule: @media (min-width: 1px) {
  @media print {
  a { top: 1px; }
  b { top: 2px; }
}
  c { }
}
   . conditionText=(min-width: 1px)
@media print{}
   CSSMediaRule: @media print {
}
   . conditionText=print
@media (prefers-color-scheme:DARK){a{}}
   CSSMediaRule: @media (prefers-color-scheme: dark) {
  a { }
}
   . conditionText=(prefers-color-scheme: dark)
@supports (display:grid) and (not (color:red)){a{}}
   CSSSupportsRule: @supports (display:grid) and (not (color:red)) {
  a { }
}
   . conditionText=(display:grid) and (not (color:red))
@supports  not  ( a:b ) {a{}}
   CSSSupportsRule: @supports not ( a:b ) {
  a { }
}
   . conditionText=not ( a:b )
@supports selector(a>b){a{}}
   CSSSupportsRule: @supports selector(a>b) {
  a { }
}
   . conditionText=selector(a>b)
@SUPPORTS (top:1px){}
   CSSSupportsRule: @supports (top:1px) {
}
   . conditionText=(top:1px)
@import 'x.css';
   CSSImportRule: @import url("x.css");
   . href=x.css layerName=null supportsText=null
@import url(x.css) print;
   CSSImportRule: @import url("x.css") print;
   . href=x.css layerName=null supportsText=null
@import url('y.css') layer(a) supports(display:grid) screen and (min-width:1px);
   CSSImportRule: @import url("y.css") layer(a) supports(display:grid) screen and (min-width: 1px);
   . href=y.css layerName=a supportsText=display:grid
@import 'z' layer;
   CSSImportRule: @import url("z") layer;
   . href=z layerName= supportsText=null
@namespace svg url(http://x.y/);
   CSSNamespaceRule: @namespace svg url("http://x.y/");
   . namespaceURI=http://x.y/ prefix=svg
@namespace 'http://x.y/';
   CSSNamespaceRule: @namespace url("http://x.y/");
   . namespaceURI=http://x.y/ prefix=
@layer a.b , c;
   CSSLayerStatementRule: @layer a.b, c;
   . nameList=a.b,c
@layer;
   
   . 
@layer{a{}}
   CSSLayerBlockRule: @layer {
  a { }
}
   . name=
@layer a.b{a{}}
   CSSLayerBlockRule: @layer a.b {
  a { }
}
   . name=a.b
@layer a,b{a{}}
   
   . 
@font-face{font-family:x;src:url(a),local('b');font-display:swap;unicode-range:U+0025-00FF, u+4??;bogus:1;font-weight:100 900}
   CSSFontFaceRule: @font-face { font-family: x; src: url("a"), local("b"); font-display: swap; unicode-range: U+25-FF, U+400-4FF; font-weight: 100 900; }
   . 
@keyframes 'a b'{FROM{top:0}50.5% , to{top:1px!important;left:2px}}
   CSSKeyframesRule: @keyframes a\ b { 
  0% { top: 0px; }
  50.5%, 100% { left: 2px; }
}
   . name=a b
@-webkit-keyframes x{0%{}}
   CSSKeyframesRule: @-webkit-keyframes x { 
  0% { }
}
   . name=x
@keyframes none{}
   
   . 
@keyframes x{bad{top:1px} 30%{animation-timing-function:ease-in;top:1px}}
   CSSKeyframesRule: @keyframes x { 
  30% { animation-timing-function: ease-in; top: 1px; }
}
   . name=x
@page{size:A4 landscape;margin:1cm}
   CSSPageRule: @page { size: a4 landscape; margin: 1cm; }
   . selectorText=
@page :First{margin:0}
   CSSPageRule: @page :first { margin: 0px; }
   . selectorText=:first
@page a:left{margin:0}
   CSSPageRule: @page a:left { margin: 0px; }
   . selectorText=a:left
@container (width>400px){a{}}
   CSSContainerRule: @container (width > 400px) {
  a { }
}
   . conditionText=(width > 400px) containerName= containerQuery=(width > 400px)
@container a not (width>400px){a{}}
   CSSContainerRule: @container a not (width > 400px) {
  a { }
}
   . conditionText=a not (width > 400px) containerName=a containerQuery=not (width > 400px)
@container style(--x:1){a{}}
   CSSContainerRule: @container style(--x: 1) {
  a { }
}
   . conditionText=style(--x: 1) containerName= containerQuery=style(--x: 1)
@property --a{syntax:'*';inherits:true}
   CSSPropertyRule: @property --a { syntax: "*"; inherits: true; }
   . name=--a syntax=* inherits=true initialValue=null
@property a{syntax:'*';inherits:true}
   
   . 
@property --b{inherits:true}
   
   . 
@counter-style c{system:fixed 3;symbols:A B;range:1 infinite;prefix:'(';bogus:1}
   CSSCounterStyleRule: @counter-style c { system: fixed 3; symbols: A B; prefix: "("; range: 1 infinite; }
   . name=c prefix="(" system=fixed 3 symbols=A B
@counter-style decimal{}
   
   . 
@scope (.a) to (.b){c{}}
   CSSScopeRule: @scope (.a) to (.b) {
  c { }
}
   . start=.a end=.b
@scope{c{}}
   CSSScopeRule: @scope {
  c { }
}
   . start=null end=null
@starting-style{a{top:1px}}
   CSSStartingStyleRule: @starting-style {
  a { top: 1px; }
}
   . 
@font-palette-values --p{font-family:x;base-palette:1}
   CSSFontPaletteValuesRule: @font-palette-values --p { font-family: x; base-palette: 1; }
   . name=--p
@view-transition{navigation:auto}
   CSSViewTransitionRule: @view-transition { navigation: auto; }
   . 
@charset 'utf-8';
   
   . 
@bogus;
   
   . 
@position-try --t{top:1px}
   CSSPositionTryRule: @position-try --t { top: 1px; }
   . name=--t
a{} <!-- b{} -->
   CSSStyleRule: a { }
   CSSStyleRule: b { }
/* x */ a /* y */ b {/* z */ top /**/:1px/* w */}
   CSSStyleRule: a b { top: 1px; }
a{top:1px;/*;*/left:2px}
   CSSStyleRule: a { top: 1px; left: 2px; }
a{content:'}'} b{}
   CSSStyleRule: a { content: "}"; }
   CSSStyleRule: b { }
a{background:url(x;y)}
   CSSStyleRule: a { background: url("x;y"); }
}a{}
   
a{top:1px
   CSSStyleRule: a { top: 1px; }
a
   
{}
   
a,{}
   
,a{}
   
a >{}
   
> a{}
   
a b >c{}
   CSSStyleRule: a b > c { }
a{top:1px}}b{}
   CSSStyleRule: a { top: 1px; }
const m = t.cssRules[0]; m.insertRule('a{}', 9) => IndexSizeError: Failed to execute 'insertRule' on 'CSSGroupingRule': the index 9 must be less than or equal to the length of the rule list.
t.cssRules[0].insertRule('') => SyntaxError: Failed to execute 'insertRule' on 'CSSGroupingRule': the rule '' is invalid and cannot be parsed.
t.cssRules[0].insertRule('@import "x";') => HierarchyRequestError: Failed to execute 'insertRule' on 'CSSGroupingRule': '@import' rules cannot be inserted inside a group rule.
t.cssRules[0].deleteRule(5) => IndexSizeError: Failed to execute 'deleteRule' on 'CSSGroupingRule': the index 5 is greated than the length of the rule list.
t.cssRules[0].insertRule('a{}', 1) + t.cssRules[0].cssText => 1@media print {
  x { }
  a { }
}
const m = matchMedia('(MIN-WIDTH:1px)'); [String(m), m.media, m.matches, m.onchange, typeof m.addListener, typeof m.removeListener, typeof m.addEventListener, m instanceof MediaQueryList, m instanceof EventTarget].join('|') => [object MediaQueryList]|(min-width: 1px)|true||function|function|function|true|true
matchMedia('screen and (max-width:0px) , bogus $').media => screen and (max-width: 0px), not all
matchMedia('').media + '|' + matchMedia('').matches => |true
matchMedia() => TypeError: Failed to execute 'matchMedia' on 'Window': 1 argument required, but only 0 present.
matchMedia('ALL').media => all
const m = matchMedia('print'); m.addEventListener('change', () => {}); m.addListener(() => {}); m.removeListener(() => {}); m.onchange = null; let n = 0; m.onchange = () => n++; m.dispatchEvent(new Event('change')); n => 1
new MediaQueryList() => TypeError: Failed to construct 'MediaQueryList': Illegal constructor
[t.cssRules[0].media.toString(), t.cssRules[0].media.mediaText].join() => print,print
Object.getPrototypeOf(CSSStyleRule).name + Object.getPrototypeOf(CSSMediaRule).name + Object.getPrototypeOf(CSSConditionRule).name + Object.getPrototypeOf(CSSGroupingRule).name + Object.getPrototypeOf(CSSStyleSheet).name + Object.getPrototypeOf(CSSKeyframesRule).name + Object.getPrototypeOf(CSSLayerBlockRule).name + Object.getPrototypeOf(CSSContainerRule).name + Object.getPrototypeOf(CSSSupportsRule).name + Object.getPrototypeOf(CSSPageRule).name + Object.getPrototypeOf(CSSStartingStyleRule).name + Object.getPrototypeOf(CSSScopeRule).name => CSSRuleCSSConditionRuleCSSGroupingRuleCSSRuleStyleSheetCSSRuleCSSGroupingRuleCSSConditionRuleCSSConditionRuleCSSGroupingRuleCSSGroupingRuleCSSGroupingRule
[String(t.cssRules[0].cssRules), t.cssRules[1].cssRules.length, t.cssRules[1].insertRule('b{top:1px}'), t.cssRules[1].cssText].join('|') => [object CSSRuleList]|0|0|y {
  left: 1px;
  & b { top: 1px; }
}
const w = document.createElement('link'); w.disabled = true; w.outerHTML + w.disabled + w.sheet => <link disabled="">truenull
const e = document.createElement('style'); e.title = 'T'; e.media = 'print'; e.textContent = 'a{}'; document.head.append(e); [e.sheet.title, e.sheet.media, e.disabled].join('|') => T|print|false
'''


RESIZE = """false 240 120
resize 340 120 true false|legacy true|change true (min-width: 300px) true true|once
resize 340 150 true false|legacy true
resize 280 150 true false|change false (min-width: 300px) true true
resize 350 100 true false|window
resize true true true
#resized true
change true true true
#narrow true
"""


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_sheets.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS style sheets of a page')
    compare('window and media changes',
            run('build/ziran-compile', 'run', 'tests/zx-image/page_resize.js'), RESIZE)


if __name__ == '__main__':
    main()
