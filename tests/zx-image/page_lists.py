#!/usr/bin/env python3
"""Check the lists of a page: children, collections, query results and class words."""
from js_json_adapter import compare, run

EXPECTED = r'''[...b.childNodes].length => 3
Array.from(b.children).length => 2
(() => { let n = 0; for (const c of b.children) n++; return n; })() => 2
(() => { let n = 0; b.childNodes.forEach((c, i, l) => { n += i; }); return n; })() => 3
typeof b.children.forEach => undefined
Object.keys(b.children).join() => 0,1
0 in b.children => true
5 in b.children => false
'length' in b.children => true
b.children instanceof HTMLCollection => true
b.childNodes instanceof NodeList => true
Object.prototype.toString.call(b.children) => [object HTMLCollection]
b.children[0].id => p
b.children.q.id => q
b.children[9] => undefined
b.children.item(9) => null
[...b.childNodes.entries()].length => 3
[...b.childNodes.keys()].join() => 0,1,2
[...b.childNodes.values()].length => 3
b.querySelectorAll('p').item(0).id => p
Array.isArray(b.querySelectorAll('p')) => false
typeof b.querySelectorAll('p').map => undefined
Array.prototype.map.call(b.children, (x) => x.id).join() => p,q
b.children === b.children => true
b.childNodes.length => 3
JSON.stringify(Object.getOwnPropertyNames(b.children)) => ["0","1","p","q"]
b.classList.length => 2
[...b.classList].join() => u,v
String(b.classList) => u v u
b.classList[0] => u
b.classList === b.classList => true
Object.prototype.toString.call(b.classList) => [object DOMTokenList]
b.dataset.x => 1
Object.keys(b.dataset).join() => x
b.querySelectorAll('p') === b.querySelectorAll('p') => false
b.getElementsByTagName('p') === b.getElementsByTagName('p') => true
b.getElementsByTagName('P').length => 2
b.getElementsByTagName('*').length => 2
b.getElementsByClassName('u') => [object HTMLCollection]
document.getElementsByClassName(' v  u ').length => 1
document.getElementsByClassName('').length => 0
document.getElementsByTagNameNS('*', 'p').length => 2
document.getElementsByTagNameNS(null, 'p').length => 0
document.getElementsByName('nn').length => 0
Object.prototype.toString.call(document.getElementsByName('x')) => [object NodeList]
b.append === b.append => true
b.append === Element.prototype.append => true
b.addEventListener === EventTarget.prototype.addEventListener => true
(() => { const l = b.children; const n = document.createElement('i'); b.append(n); const g => 3 2
JSON.stringify(b.children) => {"0":{},"1":{}}
JSON.stringify(b.childNodes) => {"0":{},"1":{},"2":{}}
JSON.stringify(b.classList) => {"0":"u","1":"v"}
JSON.stringify(b.dataset) => {"x":"1"}
Object.entries(b.dataset).join() => x,1
delete b.dataset.x && !b.hasAttribute('data-x') => true
(b.dataset.fooBar = 3, b.getAttribute('data-foo-bar')) => 3
'fooBar' in b.dataset => true
b.dataset['a-b'] = 1 => SyntaxError: Failed to set a named property 'a-b' on 'DOMStringMap': 'a-b' is not a valid property name.
b.dataset['a b'] = 1 => InvalidCharacterError: Failed to set a named property 'a b' on 'DOMStringMap': 'data-a b' is not a valid attribute name.
Object.prototype.toString.call(b.dataset) => [object DOMStringMap]
(b.children.foo = 5, b.children.foo) => 5
b.children.item() => TypeError: Failed to execute 'item' on 'HTMLCollection': 1 argument required, but only 0 present.
b.childNodes.forEach() => TypeError: undefined is not a function
b.childNodes.forEach(1) => TypeError: number 1 is not a function
[...b.childNodes.entries()].map((e) => e[0] + e[1].nodeName).join() => 0P,1#text,2P
Object.prototype.toString.call(b.childNodes.values()) => [object Array Iterator]
NodeList.prototype[Symbol.iterator] === NodeList.prototype.values => true
HTMLCollection.name + HTMLCollection.length => HTMLCollection0
new NodeList() => TypeError: Failed to construct 'NodeList': Illegal constructor
NodeList() => TypeError: Illegal constructor
Object.getOwnPropertyDescriptor(b.children, '0').enumerable => true
Object.getOwnPropertyDescriptor(b.children, 'q').enumerable => false
b.children.hasOwnProperty('p') => true
b.children.hasOwnProperty('item') => false
(b.classList.add('w', 'u', 'x'), b.className) => u v w x
(b.classList.remove('v'), b.className) => u w x
b.classList.toggle('t') + b.className => trueu w x t
b.classList.toggle('t') + b.className => falseu w x
b.classList.toggle('t', false) + b.className => falseu w x
b.classList.toggle('t', true) + b.className => trueu w x t
b.classList.replace('t', 'u') + b.className => trueu w x
b.classList.replace('zz', 'u') + b.className => falseu w x
b.classList.replace('u', 'k') + b.className => truek w x
b.classList.add('') => SyntaxError: Failed to execute 'add' on 'DOMTokenList': The token provided must not be empty.
b.classList.add('a b') => InvalidCharacterError: Failed to execute 'add' on 'DOMTokenList': The token provided ('a b') contains HTML space characters, which are not valid in tokens.
b.classList.contains('a b') => false
b.classList.contains('') => false
b.classList.contains() => TypeError: Failed to execute 'contains' on 'DOMTokenList': 1 argument required, but only 0 present.
b.classList.replace('a') => TypeError: Failed to execute 'replace' on 'DOMTokenList': 2 arguments required, but only 1 present.
b.classList.item(-1) => null
b.classList.item(0) => k
b.classList[7] => undefined
b.classList.supports('x') => TypeError: Failed to execute 'supports' on 'DOMTokenList': DOMTokenList has no supported tokens.
(b.classList.value = ' a  b a ', b.className + b.classList.length) =>  a  b a 2
(b.classList = 'c d', b.className) => c d
(b.classList.remove('c', 'd'), JSON.stringify(b.getAttribute('class'))) => ""
(() => { const e = document.createElement('p'); e.classList.remove('x'); return e.hasAttri => false
(() => { const e = document.createElement('p'); e.classList.add('x', 'x'); return e.outerH => <p class="x"></p>
[...b.classList.entries()].length => 0
(b.classList.add('m', 'n'), [...b.classList.keys()].join() + [...b.classList.values()].joi => 0,1m,n0,m;1,n
(() => { let s = ''; b.classList.forEach((v, i, l) => { s += v + i + (l === b.classList);  => m0truen1true
'0' in b.classList => true
Object.keys(b.classList).join() => 0,1
(b.classList.foo = 1, b.classList.foo) => 1
b.classList.toString() => m n
b.classList + '' => m n
(() => { const a = document.createElement('a'); a.relList.add('noopener'); return a.rel +  => noopenertruefalsetrue
(() => { const l = document.createElement('link'); return 'alternate author bookmark canon => alternate,canonical,dns-prefetch,icon,manifest,modulepreload,next,preconnect,prefetch,preload,prerender,stylesheet,apple-touch-icon,compression-dictionary
(() => { const l = document.createElement('a'); return 'alternate author bookmark canonica => noopener,noreferrer,opener
(() => { const l = document.createElement('iframe'); return 'allow-downloads allow-forms a => allow-top-navigation-to-custom-protocols
document.createElement('link').blocking.supports('render') => true
document.createElement('output').htmlFor.length => 0
document.forms.length => 0
document.links.length => 0
document.images.length => 0
document.scripts.length > 0 => true
document.anchors.length => 0
document.embeds === document.plugins => true
document.applets.length => 0
Object.prototype.toString.call(document.all) => [object HTMLAllCollection]
document.all.length > 3 => true
(() => { b.innerHTML = '<form name=f><input name=r type=radio value=1><input name=r type=r => 3 2 2 9 9 [object RadioNodeList] [object HTMLFormControlsCollection] true  0,1,2,r,tt,t 0,1,2,r,tt,t
(() => { const e = b.firstChild.elements; e.r.value = '1'; return e[0].checked + ' ' + e[1 => true false1
(() => { b.innerHTML = '<select><option>a<option>b<option>c</select>'; const s = b.firstCh => 3 [object HTMLOptionsCollection] 0 2 5 z a|c|||z 1 n a  n 1 1
(() => { b.innerHTML = '<input type=radio name=a id=r1 checked><input type=radio name=a id => false,true,true,true
(() => { r1.click(); return [r1, r2, r3, r4].map((e) => e.checked).join(); })() => true,false,true,true
(() => { let s = ''; r2.oninput = () => { s += 'i'; }; r2.onchange = () => { s += 'c'; };  => icfalse,true
(() => { r1.onclick = (e) => { e.preventDefault(); }; r1.click(); return [r1, r2].map((e)  => false,true
(() => { b.innerHTML = '<label id=l>x <b id=x>y</b><input id=k type=checkbox></label><labe => true,false,true,false
(() => { let n = 0; l.onclick = () => { n++; }; l.click(); return n; })() => 2
(() => { b.innerHTML = '<details id=d><summary><i id=i>s</i></summary>x</details><form id= => true 1 1
(() => { b.innerHTML = '<select><option name=x id=y>a</select>'; const o = b.firstChild.op => 0,y,xtrue
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_lists.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_traversal.ts')
    compare('typed traversal', output, 'true\n' * 8 + '0:true,1:true\n2\none\ntwo\n')
    print('PASS lists and typed traversal of a page')


if __name__ == '__main__':
    main()
