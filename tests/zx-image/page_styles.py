#!/usr/bin/env python3
"""Styles that the scripts of a page read and write."""
from js_json_adapter import run

EXPECTED = r'''s.constructor.name + ' ' + (s instanceof CSSStyleDeclaration) + ' ' + String(s) + ' ' + (b.style === b.style) => CSSStyleDeclaration true [object CSSStyleDeclaration] true
Object.getOwnPropertyNames(CSSStyleDeclaration.prototype).filter(n => /^(get|set|item|remove)/.test(n)).sort().join() => getPropertyPriority,getPropertyValue,item,removeProperty,setProperty
s.setProperty('color', 'red'); s.setProperty('margin', '1px 2px', 'important'); s.cssText => color: red; margin: 1px 2px !important;
s.cssText = 'color:red;margin:1px !important'; s.getPropertyPriority('margin') + '|' + s.getPropertyPriority('margin-top') + '|' + s.getPropertyPriority('color') + '|' + s.getPropertyPriority('x') => important|important||
s.cssText = 'color:red;margin:1px'; s.removeProperty('margin') + '|' + s.removeProperty('nope') + '|' + s.cssText + '|' + s.length => ||color: red;|1
s.setProperty('grid-gap', 'initial', 'important'); [s.gap, s.getPropertyPriority('grid-gap'), s.removeProperty('grid-gap'), s.length].join('|') => initial|important||0
s.pageBreakBefore = 'always'; [s.breakBefore, s.pageBreakBefore, s.removeProperty('page-break-before'), s.length].join('|') => page|always||0
s.setProperty('grid', 'inherit', 'important'); [s.gridTemplateRows, s.gridAutoFlow, s.getPropertyPriority('grid-template'), s.removeProperty('grid'), s.length].join('|') => inherit|inherit|important||0
s.scrollMarginInline = '2px 3px'; [s.scrollMarginInlineStart, s.scrollMarginInlineEnd, s.removeProperty('scroll-margin-inline'), s.length].join('|') => 2px|3px||0
['none', 'inherit', 'none'].map(x => { s.setProperty('grid', x); return s.getPropertyValue('grid') + ':' + s.getPropertyValue('grid-auto-flow') }).join('|') => none:row|inherit:inherit|none:row
['aside / size', 'inherit', 'aside / size'].map(x => { s.setProperty('container', x); return s.getPropertyValue('container') + ':' + s.getPropertyValue('container-name') }).join('|') => aside / size:aside|inherit:inherit|aside / size:aside
['wrap', 'inherit', 'wrap'].map(x => { s.setProperty('text-wrap', x); return s.getPropertyValue('text-wrap') + ':' + s.getPropertyValue('text-wrap-mode') }).join('|') => wrap:wrap|inherit:inherit|wrap:wrap
['left top', 'inherit', 'left top'].map(x => { s.setProperty('mask-position', x); return s.getPropertyValue('mask-position') + ':' + s.getPropertyValue('-webkit-mask-position-x') }).join('|') => left top:left|inherit:inherit|left top:left
['none', 'inherit', 'none'].map(x => { s.setProperty('marker', x); return s.getPropertyValue('marker') + ':' + s.getPropertyValue('marker-start') }).join('|') => none:none|inherit:inherit|none:none
['normal', 'inherit', 'normal'].map(x => { s.setProperty('animation-range', x); return s.getPropertyValue('animation-range') + ':' + s.getPropertyValue('animation-range-start') }).join('|') => normal:normal|inherit:inherit|normal:normal
['none', 'inherit', 'none'].map(x => { s.setProperty('text-emphasis', x); return s.getPropertyValue('text-emphasis') + ':' + s.getPropertyValue('text-emphasis-style') }).join('|') => none:none|inherit:inherit|none:none
['none', 'inherit', 'none'].map(x => { s.setProperty('font-synthesis', x); return s.getPropertyValue('font-synthesis') + ':' + s.getPropertyValue('font-synthesis-style') }).join('|') => none:none|inherit:inherit|none:none
['none', 'inherit', 'none'].map(x => { s.setProperty('grid-template', x); return s.getPropertyValue('grid-template') + ':' + s.getPropertyValue('grid-template-areas') }).join('|') => none:none|inherit:inherit|none:none
s.cssText = 'color:red;top:1px'; [s.item(0), s.item(1), s.item(2), s[1], s[9], s.length].join('|') => color|top||top||2
s.cssText = 'color:red;top:1px'; [...s].join() + ' ' + Array.from(s).length => color,top 2
s.marginTop = '5px'; s.marginTop + s['margin-top'] + s.getPropertyValue('margin-top') => 5px5px5px
s.marginTop = 'nonsense'; s.marginTop = '5px'; s.marginTop = 'bad'; s.marginTop => 5px
s.marginTop = '5px'; s.marginTop = ''; s.cssText + '|' + s.length => |0
s.marginTop = '5px'; s.marginTop = null; s.cssText + '|' + s.length => |0
s.marginTop = '5px'; s.marginTop = undefined; s.cssText + '|' + s.length => margin-top: 5px;|1
s.cssFloat = 'left'; s.cssText + s.float + s.cssFloat => float: left;leftleft
s.webkitTransform = 'scale(2)'; s.cssText + s.transform + s.WebkitTransform => transform: scale(2);scale(2)scale(2)
s.setProperty('--x', ' 5px '); s.cssText + '|' + s.getPropertyValue('--x') + '|' + s.length + s[0] => --x: 5px;|5px|1--x
s.setProperty('--X', 'a'); s.setProperty('--x', 'b'); s.cssText => --X: a; --x: b;
s.setProperty('COLOR', 'red'); s.cssText + s.getPropertyValue('Color') => color: red;red
s.setProperty('color', 'red !important'); s.cssText + '|' => |
s.setProperty('color', 'red', 'bogus'); s.cssText + '|' => |
s.setProperty('color', 'red', 'IMPORTANT'); s.cssText + '|' => color: red !important;|
s.setProperty('color', 'red', 'important'); s.setProperty('color', 'blue'); s.cssText => color: blue;
s.setProperty('color') => TypeError: Failed to execute 'setProperty' on 'CSSStyleDeclaration': 2 arguments required, but only 1 present.
s.getPropertyValue() => TypeError: Failed to execute 'getPropertyValue' on 'CSSStyleDeclaration': 1 argument required, but only 0 present.
s.color = 'red'; s.foo = 5; s.foo + ' ' + ('foo' in s) + ('color' in s) + ('bogus' in s) + ('length' in s) + ('setProperty' in s) + (0 in s) + (5 in s) => 5 truetruefalsetruetruetruefalse
b.style = 'color: blue; TOP:1px'; b.getAttribute('style') + '|' + s.color + s.top => color: blue; top: 1px;|blue1px
b.setAttribute('style', 'color:red;;x:y'); b.getAttribute('style') + '|' + s.cssText => color:red;;x:y|color: red;
b.setAttribute('style', 'color:red;x:y'); s.top = '1px'; b.getAttribute('style') => color: red; top: 1px;
s.color = 'red'; s.color = ''; String(b.getAttribute('style')) + b.hasAttribute('style') => true
b.removeAttribute('style'); s.color + '|' + s.cssText + '|' + s.length => ||0
s.cssText = 'margin:1px;margin-left:2px'; s.cssText + s.margin => margin: 1px 1px 1px 2px;1px 1px 1px 2px
s.cssText = 'margin:1px'; s.marginTop + s.marginLeft + s.margin + '|' + s.length => 1px1px1px|4
s.cssText = 'border:1px solid red'; s.borderTopColor + s.borderWidth + s.border + '|' + s.borderTop => red1px1px solid red|1px solid red
s.cssText = 'top:1px;left:2px;color:red'; s.left = '5px'; s.cssText => top: 1px; left: 5px; color: red;
s.cssText = 'top:1px;margin:3px'; s.margin = '4px 5px'; s.cssText => top: 1px; margin: 4px 5px;
s.cssText = 'background:red'; s.backgroundColor + s.backgroundImage + s.background => redinitialred
s.font = '12px serif'; s.fontSize + s.fontFamily + s.lineHeight => 12pxserifnormal
s.opacity = 0.5; s.zIndex = 3; s.flexGrow = 1; s.width = 5; s.cssText => opacity: 0.5; z-index: 3; flex-grow: 1;
s.opacity = '0.50'; s.opacity => 0.5
s.transform = 'translate(1px,2px)'; s.transform => translate(1px, 2px)
s.cssText = 5; s.cssText + '|' => |
s.parentRule + '|' + s.length => null|0
Object.keys(s).length > 300 => true
s.cssText = 'color:red'; JSON.stringify([s.color, s.top, s.bogus, s.getPropertyValue('bogus')]) => ["red","",null,""]
c.constructor === s.constructor && c.length > 300 => true
c.color + c.getPropertyValue('color') + c['font-size'] + c.fontSize => rgb(0, 0, 0)rgb(0, 0, 0)16px16px
c.setProperty('color', 'red') => NoModificationAllowedError: Failed to execute 'setProperty' on 'CSSStyleDeclaration': These styles are computed, and therefore the 'color' property is read-only.
c.color = 'red' => NoModificationAllowedError: Failed to set a named property 'color' on 'CSSStyleDeclaration': These styles are computed, and therefore the 'color' property is read-only.
c.cssText = 'color:red' => NoModificationAllowedError: Failed to set the 'cssText' property on 'CSSStyleDeclaration': These styles are computed, and therefore read-only.
c.removeProperty('color') => NoModificationAllowedError: Failed to execute 'removeProperty' on 'CSSStyleDeclaration': These styles are computed, and therefore the 'color' property is read-only.
c.getPropertyPriority('color') + '|' + c.cssText.length + '|' + c.bogus + c.getPropertyValue('bogus') + '|' => |0|undefined|
b.style.color = 'rgb(1,2,3)'; c.color => rgb(1, 2, 3)
b.style.display = 'none'; const d = c.display; b.style.display = ''; d + c.display => noneblock
b.style.setProperty('--y', ' 1px'); c.getPropertyValue('--y') + '|' + getComputedStyle(b.firstChild).getPropertyValue('--y') => 1px|1px
b.style.cssText = 'width:50%;height:10px;border:1px solid'; [c.borderTopWidth, c.height, c.borderColor].join() => 1px,10px,rgb(0, 0, 0)
typeof c[0] + (c.item(0) === c[0]) => stringtrue
getComputedStyle(b, '::before').content + getComputedStyle(b, '::before').display => noneinline
try { getComputedStyle(null) } catch (e) { e.message }; getComputedStyle({}) => TypeError: Failed to execute 'getComputedStyle' on 'Window': parameter 1 is not of type 'Element'.
getComputedStyle() => TypeError: Failed to execute 'getComputedStyle' on 'Window': 1 argument required, but only 0 present.
const q = document.createElement('p'); q.style.color = 'red'; [getComputedStyle(q).color, getComputedStyle(q).length, q.outerHTML].join('|') => |0|<p style="color: red;"></p>
window.getComputedStyle(b).position + document.defaultView.getComputedStyle(b).position => staticstatic
b.innerHTML = '<style>.k{color:red;margin:1px 2px}@media (min-width:1px){.k{top:5px}}@media print{.k{left:1px}}#z.k{--v:3px;width:var(--v)}</style><p id=z class=k></p>'; const z = getComputedStyle(b.lastChild); [z.color, z.marginLeft, z.top, z.left, z.width].join() => rgb(255, 0, 0),2px,5px,auto,3px
CSS.supports('padding', '10%') + '' + CSS.supports('width', '5') + CSS.supports('(display: grid) and (not (color: bogus))') + CSS.supports('grid-template-columns', 'repeat(auto-fill, minmax(80px, 1fr))') => truefalsetruetrue
CSS.escape('1a b#') => \31 a\ b\#
font-stretch:condensed => font-stretch: condensed; | 1
font-stretch:75% => font-stretch: 75%; | 1
font-variant-caps:small-caps => font-variant-caps: small-caps; | 1
font-style:italic => font-style: italic; | 1
font-style:oblique 10deg => font-style: oblique 10deg; | 1
font-weight:750 => font-weight: 750; | 1
line-height:2 => line-height: 2; | 1
grid-row-start:a => grid-row-start: a; | 1
grid-row-start:span 2 => grid-row-start: span 2; | 1
grid-row-start:2 a => grid-row-start: 2 a; | 1
grid-area:1 / 2 / 3 / 4 => grid-area: 1 / 2 / 3 / 4; | 4
grid-area:a / b => grid-area: a / b; | 4
background-size:cover => background-size: cover; | 1
background-size:10px 20% => background-size: 10px 20%; | 1
background-position-x:center => background-position-x: center; | 1
background-position-x:right 10px => background-position-x: right 10px; | 1
background-color:blue => background-color: blue; | 1
background-image:url(a.png), none => background-image: url("a.png"), none; | 1
animation-duration:auto => animation-duration: auto; | 1
background:url(a.png), red => background: url("a.png"), red; | 9
background:url(a.png) center, url(b.png) left top => background: url("a.png") center center, url("b.png") left top; | 9
transition:none => transition: none; | 5
transition:width 1s ease-in, height 2s linear 1s => transition: width 1s ease-in, height 2s linear 1s; | 5
transition-property:all, width => transition-property: all, width; | 1
background:linear-gradient(red, blue) => background: linear-gradient(red, blue); | 9
background-image:linear-gradient(to right, red 10%, #00f) => background-image: linear-gradient(to right, red 10%, rgb(0, 0, 255)); | 1
transform:none => transform: none; | 1
transform:matrix(1,0,0,1,0,0) => transform: matrix(1, 0, 0, 1, 0, 0); | 1
transform:scale(2) rotate(45DEG) => transform: scale(2) rotate(45deg); | 1
filter:none => filter: none; | 1
filter:drop-shadow(0 0 2px red) => filter: drop-shadow(red 0px 0px 2px); | 1
clip-path:inset(0 5px) => clip-path: inset(0px 5px); | 1
cursor:url(a.cur), pointer => cursor: url("a.cur"), pointer; | 1
content:'a' counter(x) => content: "a" counter(x); | 1
content:"\201c" => content: "“"; | 1
quotes:none => quotes: none; | 1
counter-reset:a 2 b => counter-reset: a 2 b 0; | 1
will-change:auto => will-change: auto; | 1
object-fit:COVER => object-fit: cover; | 1
object-position:10px => object-position: 10px center; | 1
aspect-ratio:16/9 => aspect-ratio: 16 / 9; | 1
aspect-ratio:auto => aspect-ratio: auto; | 1
inset-inline:1px 2px => inset-inline: 1px 2px; | 2
margin-block:1px => margin-block: 1px; | 2
padding-inline:0 1em => padding-inline: 0px 1em; | 2
border-block:1px solid => border-block: 1px solid; | 6
border-inline-start:2px => border-inline-start: 2px; | 3
place-content:center => place-content: center; | 2
place-items:start end => place-items: start end; | 2
place-self:center => place-self: center; | 2
align-items:center => align-items: center; | 1
justify-content:space-between => justify-content: space-between; | 1
align-self:flex-end => align-self: flex-end; | 1
order:-1 => order: -1; | 1
flex-basis:0 => flex-basis: 0px; | 1
flex-grow:.5 => flex-grow: 0.5; | 1
text-shadow:1px 1px red, 0 0 2px => text-shadow: red 1px 1px, 0px 0px 2px; | 1
word-break:break-all => word-break: break-all; | 1
white-space:pre-wrap => white-space: pre-wrap; | 2
white-space:NOWRAP => white-space: nowrap; | 2
overflow-wrap:anywhere => overflow-wrap: anywhere; | 1
user-select:none => user-select: none; | 1
-webkit-user-select:none => user-select: none; | 1
pointer-events:none => pointer-events: none; | 1
touch-action:pan-x pan-y => touch-action: pan-x pan-y; | 1
scroll-snap-type:x mandatory => scroll-snap-type: x mandatory; | 1
scroll-behavior:smooth => scroll-behavior: smooth; | 1
scroll-padding:1px 2px => scroll-padding: 1px 2px; | 4
resize:both => resize: both; | 1
tab-size:4 => tab-size: 4; | 1
columns:2 100px => columns: 100px 2; | 4
column-gap:normal => column-gap: normal; | 1
row-gap:1em => row-gap: 1em; | 1
grid-template-areas:"a b" "c d" => grid-template-areas: "a b" "c d"; | 1
grid-template-rows:[x] 1fr [y] => grid-template-rows: [x] 1fr [y]; | 1
grid-auto-flow:dense => grid-auto-flow: dense; | 1
grid-gap:1px => gap: 1px; | 2
accent-color:red => accent-color: red; | 1
caret-color:auto => caret-color: auto; | 1
color-scheme:light dark => color-scheme: light dark; | 1
isolation:isolate => isolation: isolate; | 1
mix-blend-mode:multiply => mix-blend-mode: multiply; | 1
backdrop-filter:blur(1px) => backdrop-filter: blur(1px); | 1
mask-image:url(a.png) => mask-image: url("a.png"); | 1
fill:red => fill: red; | 1
stroke-width:2 => stroke-width: 2; | 1
vertical-align:5px => vertical-align: 5px; | 1
vertical-align:TOP => vertical-align: top; | 1
direction:rtl => direction: rtl; | 1
writing-mode:vertical-rl => writing-mode: vertical-rl; | 1
hyphens:auto => hyphens: auto; | 1
text-overflow:ellipsis => text-overflow: ellipsis; | 1
text-transform:Uppercase => text-transform: uppercase; | 1
text-indent:5px => text-indent: 5px; | 1
font-variant:small-caps => font-variant: small-caps; | 7
font-variant-numeric:tabular-nums => font-variant-numeric: tabular-nums; | 1
font-feature-settings:"liga" 0 => font-feature-settings: "liga" 0; | 1
font-variation-settings:"wght" 400 => font-variation-settings: "wght" 400; | 1
bogus:1 =>  | 0
color:bogus =>  | 0
width:-5px =>  | 0
margin:-5px => margin: -5px; | 4
padding:-5px =>  | 0
opacity:50% => opacity: 0.5; | 1
opacity:2 => opacity: 2; | 1
z-index:1.5 =>  | 0
z-index:auto => z-index: auto; | 1
top:auto => top: auto; | 1
display:flex => display: flex; | 1
display:bogus =>  | 0
position:sticky => position: sticky; | 1
float:RIGHT => float: right; | 1
clear:both => clear: both; | 1
visibility:hidden => visibility: hidden; | 1
overflow:clip => overflow: clip; | 2
overflow-x:auto => overflow-x: auto; | 1
box-sizing:border-box => box-sizing: border-box; | 1
table-layout:fixed => table-layout: fixed; | 1
border-collapse:collapse => border-collapse: collapse; | 1
border-spacing:1px 2px => border-spacing: 1px 2px; | 2
caption-side:bottom => caption-side: bottom; | 1
empty-cells:hide => empty-cells: hide; | 1
list-style-type:'x' => list-style-type: "x"; | 1
zoom:50% => zoom: 50%; | 1
all:initial => all: initial; | 1
contain:layout paint => contain: layout paint; | 1
min-width:auto => min-width: auto; | 1
max-width:none => max-width: none; | 1
width:max-content => width: max-content; | 1
width:fit-content(10px) =>  | 0
width:min(1px,2%) => width: min(1px, 2%); | 1
width:clamp(1px, 2%, 3px) => width: clamp(1px, 2%, 3px); | 1
translate:10px => translate: 10px; | 1
rotate:45deg => rotate: 45deg; | 1
scale:2 => scale: 2; | 1
perspective:100px => perspective: 100px; | 1
outline-style:auto => outline-style: auto; | 1
border-style:solid none => border-style: solid none; | 4
border-left-color:Transparent => border-left-color: transparent; | 1
transition-timing-function:cubic-bezier(.1,.7,1,.1) => transition-timing-function: cubic-bezier(0.1, 0.7, 1, 0.1); | 1
transition-timing-function:steps(2,end) => transition-timing-function: steps(2); | 1
animation-iteration-count:infinite => animation-iteration-count: infinite; | 1
margin:1px 2px 3px 4px 5px =>  | 0
color:red blue =>  | 0
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_styles.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS styles of a page')


if __name__ == '__main__':
    main()
