#!/usr/bin/env python3
"""Check attributes, texts and comments of a page."""
from js_json_adapter import run

EXPECTED = r'''[b.getAttribute('ID'), b.getAttribute('no'), b.hasAttribute('Class'), b.hasAttributes(), b => b||true|true|id,class,data-x
(b.setAttribute('FOO', 5), b.getAttribute('foo') + b.outerHTML.slice(0, 50)) => 5<div id="b" class="u v u" data-x="1" foo="5"><p id
b.setAttribute('a b', 1) => InvalidCharacterError: Failed to execute 'setAttribute' on 'Element': 'a b' is not a valid attribute name.
b.setAttribute('', 1) => InvalidCharacterError: Failed to execute 'setAttribute' on 'Element': '' is not a valid attribute name.
b.setAttribute('x') => TypeError: Failed to execute 'setAttribute' on 'Element': 2 arguments required, but only 1 present.
b.getAttribute() => TypeError: Failed to execute 'getAttribute' on 'Element': 1 argument required, but only 0 present.
b.setAttribute("q'", 1) => undefined
(b.setAttribute('n', null), b.getAttribute('n')) => null
[b.toggleAttribute('t'), b.hasAttribute('t'), b.toggleAttribute('t'), b.hasAttribute('t'), => true,true,false,false,true,true,false,true,,false
b.toggleAttribute(' ') => InvalidCharacterError: Failed to execute 'toggleAttribute' on 'Element': ' ' is not a valid attribute name.
b.toggleAttribute() => TypeError: Failed to execute 'toggleAttribute' on 'Element': 1 argument required, but only 0 present.
(b.removeAttribute('foo'), b.removeAttribute('nothing'), b.removeAttribute("q'"), b.remove => id,class,data-x
b.attributes.length => 3
b.attributes[0].name + '=' + b.attributes[0].value => id=b
b.attributes.item(1).name => class
b.attributes.item(9) => null
b.attributes[9] => undefined
b.attributes.id.value => b
b.attributes.nothing => undefined
b.attributes.getNamedItem('CLASS').value => u v u
b.attributes.getNamedItem('x') => null
b.attributes === b.attributes => true
b.attributes[0] === b.attributes.id && b.getAttributeNode('id') === b.attributes[0] => true
Object.keys(b.attributes).join() => 0,1,2
Object.getOwnPropertyNames(b.attributes).join() => 0,1,2,id,class,data-x
[...b.attributes].map((a) => a.name + '=' + a.value).join() => id=b,class=u v u,data-x=1
Array.from(b.attributes, (a) => a.name).join() => id,class,data-x
'id' in b.attributes => true
'no' in b.attributes => false
0 in b.attributes => true
b.attributes instanceof NamedNodeMap => true
Object.prototype.toString.call(b.attributes) + b.attributes[0] => [object NamedNodeMap][object Attr]
b.attributes.hasOwnProperty('id') => true
b.attributes.constructor.name => NamedNodeMap
(() => { const a = b.getAttributeNode('id'); return [a.nodeType, a.nodeName, a.localName,  => 2|id|id|||true|true|b|b|||true|false|0
b.getAttributeNode('id') instanceof Attr && b.getAttributeNode('id') instanceof Node => true
(() => { const a = b.getAttributeNode('data-x'); a.value = 'new'; const one = b.dataset.x; => new|other|other||
(() => { const a = document.createAttribute('Data-Y'); a.value = 'w'; const old = b.setAtt => data-y||w|true|true|true
(() => { const a = document.createAttribute('data-y'); a.value = 'z'; const was = b.getAtt => true|w||z
p.setAttributeNode(b.getAttributeNode('id')) => InUseAttributeError: Failed to execute 'setAttributeNode' on 'Element': The node provided is an attribute node that is already an attribute of another Element; attribute nodes must be explicitly cloned.
b.setAttributeNode('x') => TypeError: Failed to execute 'setAttributeNode' on 'Element': parameter 1 is not of type 'Attr'.
b.removeAttributeNode(document.createAttribute('id')) => NotFoundError: Failed to execute 'removeAttributeNode' on 'Element': The node provided is owned by another element.
(() => { const a = b.getAttributeNode('data-y'); const r = b.removeAttributeNode(a); retur => true,z,false
b.removeAttributeNode() => TypeError: Failed to execute 'removeAttributeNode' on 'Element': 1 argument required, but only 0 present.
b.attributes.removeNamedItem('zz') => NotFoundError: Failed to execute 'removeNamedItem' on 'NamedNodeMap': No item with name 'zz' was found.
(() => { b.title = 't'; const a = b.attributes.removeNamedItem('title'); return a.value +  => tfalse[]
(() => { const a = document.createAttribute('lang'); a.value = 'de'; b.attributes.setNamed => de
document.createAttribute('') => InvalidCharacterError: Failed to execute 'createAttribute' on 'Document': The localName provided ('') contains an invalid character.
document.createAttribute() => TypeError: Failed to execute 'createAttribute' on 'Document': 1 argument required, but only 0 present.
document.createAttribute('a b') => InvalidCharacterError: Failed to execute 'createAttribute' on 'Document': The localName provided ('a b') contains an invalid character.
(() => { const a = b.getAttributeNode('id').cloneNode(); return [a.value, a.ownerElement,  => b,,true,false
(b.setAttributeNS(null, 'Mixed', 1), b.getAttributeNS(null, 'Mixed') + b.getAttributeNS('' => 11falsenull
b.setAttributeNS(null, 'a:b', 1) => NamespaceError: Failed to execute 'setAttributeNS' on 'Element': '' is an invalid namespace for attributes.
(() => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'use'); s.setAtt => #a|#a|xlink:href|href|xlink|http://www.w3.org/1999/xlink|false
(() => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'use'); s.setAtt => 0
b.getAttributeNS(null) => TypeError: Failed to execute 'getAttributeNS' on 'Element': 2 arguments required, but only 1 present.
[b.ariaLabel, b.role, b.ariaHidden].join('|') => ||
(b.ariaHidden = 'true', b.role = 'button', b.ariaValueNow = 5, b.getAttribute('aria-hidden => truebutton55
(b.role = null, b.ariaHidden = null, b.hasAttribute('role') + '' + b.hasAttribute('aria-hi => falsefalsenull
(() => { const t = document.createTextNode('hello world'); t.appendData('!'); const a = t. => hello world!|hello, world!|world!|moon!|oo|on!|5
document.createTextNode('ab').substringData(3, 1) => IndexSizeError: Failed to execute 'substringData' on 'CharacterData': The offset 3 is greater than the node's length (2).
document.createTextNode('ab').insertData(-1, 'x') => IndexSizeError: Failed to execute 'insertData' on 'CharacterData': The offset 4294967295 is greater than the node's length (2).
document.createTextNode('ab').deleteData(1) => TypeError: Failed to execute 'deleteData' on 'CharacterData': 2 arguments required, but only 1 present.
document.createTextNode('ab').appendData() => TypeError: Failed to execute 'appendData' on 'CharacterData': 1 argument required, but only 0 present.
(() => { const c = document.createComment('abc'); c.replaceData(1, 1, 'XY'); return c.data => aXYcaXYc4
(() => { const t = document.createTextNode('ä€😀z'); return [t.length, t.substringData(1,  => 5,€,z
(() => { const m = document.createElement('p'); m.append('hello world'); const t = m.first => hello| world|2|true|hello world|hello world
document.createTextNode('ab').splitText(3) => IndexSizeError: Failed to execute 'splitText' on 'Text': The offset 3 is larger than the Text node's length.
document.createTextNode('ab').splitText() => TypeError: Failed to execute 'splitText' on 'Text': 1 argument required, but only 0 present.
document.createTextNode('ab').splitText(1).data => b
(() => { const t = document.createTextNode('ab'); t.data = null; const a = t.data; t.nodeV => |c|7
(() => { b.nodeValue = 'x'; document.textContent = 'y'; return b.nodeValue + '' + document => nullnulltrue
Object.getPrototypeOf(document.createTextNode('')).constructor.name + document.createTextN => TextsplitText
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_attributes.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS attributes and texts of a page')


if __name__ == '__main__':
    main()
