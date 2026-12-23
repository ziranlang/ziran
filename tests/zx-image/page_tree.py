#!/usr/bin/env python3
"""Check how nodes of a page go in and out of its tree."""
from js_json_adapter import run

EXPECTED = r'''(b.append('x', document.createElement('i'), 5, null), b.innerHTML) => <p id="p">1</p>t<p id="q">2</p>x<i></i>5null
(b.prepend('y', q), b.innerHTML) => y<p id="q">2</p><p id="p">1</p>tx<i></i>5null
(b.replaceChildren(p, q), b.innerHTML) => <p id="p">1</p><p id="q">2</p>
(b.replaceChildren(), b.innerHTML) => 
(b.append(p, q), p.before('1', '2'), b.innerHTML) => 12<p id="p">1</p><p id="q">2</p>
(p.after(q, '3'), b.innerHTML) => 12<p id="p">1</p><p id="q">2</p>3
(p.before(q), b.innerHTML) => 12<p id="q">2</p><p id="p">1</p>3
(q.after(q, '4'), b.innerHTML) => 12<p id="q">2</p>4<p id="p">1</p>3
(q.before(p, q), b.innerHTML) => 12<p id="p">1</p><p id="q">2</p>43
(q.replaceWith('5', p), b.innerHTML) => 125<p id="p">1</p>43
(p.replaceWith(p), b.innerHTML) => 125<p id="p">1</p>43
(p.replaceWith(), b.innerHTML) => 12543
p.replaceWith('x') => undefined
p.before('x') => undefined
(b.replaceChildren('a'), b.firstChild.replaceWith(p, q), b.innerHTML) => <p id="p">1</p><p id="q">2</p>
(b.firstChild.firstChild.after('z', 'w'), b.innerHTML) => <p id="p">1zw</p><p id="q">2</p>
b.insertAdjacentElement('beforebegin', document.createElement('u')).localName + document.b => u<u></u><div id="b" class="u v 
(b.previousSibling.remove(), b.insertAdjacentElement('AFTERBEGIN', q) === q) + b.innerHTML => true<p id="q">2</p><p id="p">1zw</p>
(b.insertAdjacentElement('beforeEnd', q), b.innerHTML) => <p id="p">1zw</p><p id="q">2</p>
(p.insertAdjacentElement('afterend', document.createElement('s')), b.innerHTML) => <p id="p">1zw</p><s></s><p id="q">2</p>
document.createElement('p').insertAdjacentElement('beforebegin', p) => null
b.insertAdjacentElement('x', p) => SyntaxError: Failed to execute 'insertAdjacentElement' on 'Element': The value provided ('x') is not one of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.
b.insertAdjacentElement('beforeend', 'p') => TypeError: Failed to execute 'insertAdjacentElement' on 'Element': parameter 2 is not of type 'Element'.
b.insertAdjacentElement('beforeend') => TypeError: Failed to execute 'insertAdjacentElement' on 'Element': 2 arguments required, but only 1 present.
b.insertAdjacentText('beforeend', '<t>') + b.innerHTML => undefined<p id="p">1zw</p><s></s><p id="q">2</p>&lt;t&gt;
b.insertAdjacentText('afterbegin', 5) + b.innerHTML => undefined5<p id="p">1zw</p><s></s><p id="q">2</p>&lt;t&gt;
b.insertAdjacentHTML('x', 'y') => SyntaxError: Failed to execute 'insertAdjacentHTML' on 'Element': The value provided ('x') is not one of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.
document.createElement('p').insertAdjacentHTML('afterend', 'y') => NoModificationAllowedError: Failed to execute 'insertAdjacentHTML' on 'Element': The element has no parent.
b.replaceChild(document.createElement('hr'), q) === q => true
b.innerHTML => 5<p id="p">1zw</p><s></s><hr>&lt;t&gt;
b.replaceChild(p, p) === p => true
b.innerHTML => 5<p id="p">1zw</p><s></s><hr>&lt;t&gt;
b.replaceChild(p, q) => NotFoundError: Failed to execute 'replaceChild' on 'Node': The node to be replaced is not a child of this node.
b.replaceChild(p) => TypeError: Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 1 present.
b.replaceChild(p, null) => TypeError: Failed to execute 'replaceChild' on 'Node': parameter 2 is not of type 'Node'.
b.appendChild(b) => HierarchyRequestError: Failed to execute 'appendChild' on 'Node': The new child element contains the parent.
b.appendChild(document.body) => HierarchyRequestError: Failed to execute 'appendChild' on 'Node': The new child element contains the parent.
b.appendChild('x') => TypeError: Failed to execute 'appendChild' on 'Node': parameter 1 is not of type 'Node'.
b.appendChild() => TypeError: Failed to execute 'appendChild' on 'Node': 1 argument required, but only 0 present.
b.appendChild(null) => TypeError: Failed to execute 'appendChild' on 'Node': parameter 1 is not of type 'Node'.
b.appendChild(document) => HierarchyRequestError: Failed to execute 'appendChild' on 'Node': The new child element contains the parent.
b.insertBefore(p, q) => NotFoundError: Failed to execute 'insertBefore' on 'Node': The node before which the new node is to be inserted is not a child of this node.
b.insertBefore(p) => TypeError: Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 1 present.
b.insertBefore(q, undefined) === q => true
b.insertBefore(p, null) === p && b.innerHTML => 5<s></s><hr>&lt;t&gt;<p id="q">2</p><p id="p">1zw</p>
b.removeChild(document.head) => NotFoundError: Failed to execute 'removeChild' on 'Node': The node to be removed is not a child of this node.
b.removeChild('x') => TypeError: Failed to execute 'removeChild' on 'Node': parameter 1 is not of type 'Node'.
b.firstChild.appendChild(p) => HierarchyRequestError: Failed to execute 'appendChild' on 'Node': This node type does not support this method.
document.appendChild(p) => HierarchyRequestError: Failed to execute 'appendChild' on 'Node': Only one element on document allowed.
document.append('x') => HierarchyRequestError: Failed to execute 'append' on 'Document': Nodes of type '#text' may not be inserted inside nodes of type '#document'.
document.append(p) => HierarchyRequestError: Failed to execute 'append' on 'Document': Only one element on document allowed.
document.appendChild(document.implementation.createHTMLDocument('').doctype || p) => HierarchyRequestError: Failed to execute 'appendChild' on 'Node': Can't insert a doctype after the root element.
document.createElement('p').append(document.createDocumentFragment()) => undefined
(() => { const f = document.createDocumentFragment(); f.append('a', p, q); b.replaceChildr => 0a<p id="p">1zw</p><p id="q">2</p>
(() => { const f = document.createDocumentFragment(); f.append(document.createElement('i') => a<p id="p">1zw</p><i></i>k<p id="q">2</p>
(() => { const f = document.createDocumentFragment(); f.append(p); return f.getElementById => true
(() => { b.replaceChildren('a', '', 'b', q, '', 'c'); b.normalize(); return b.childNodes.l => 3ab<p id="q">2</p>c
(() => { q.append('m', 'n'); b.normalize(); return q.childNodes.length + q.textContent; }) => 12mn
b.hasChildNodes() + '' + document.createElement('p').hasChildNodes() => truefalse
b.getRootNode() === document => true
p.getRootNode() === p => false
(() => { const h = document.createElement('div'); b.append(h); const s = h.attachShadow({  => truetrue
b.isSameNode(b) + '' + b.isSameNode(q) + b.isSameNode(null) => truefalsefalse
b.isEqualNode(b.cloneNode(true)) + '' + b.isEqualNode(b.cloneNode()) + b.isEqualNode(null) => truefalsefalse
(() => { const x = document.createElement('p'), y = document.createElement('p'); x.id = 'a => falsetrue
b.contains(q) + '' + b.contains(b) + b.contains(null) + q.contains(b) => truetruefalsefalse
b.contains() => TypeError: Failed to execute 'contains' on 'Node': 1 argument required, but only 0 present.
b.contains({}) => TypeError: Failed to execute 'contains' on 'Node': parameter 1 is not of type 'Node'.
b.compareDocumentPosition(q) + ' ' + q.compareDocumentPosition(b) + ' ' + b.compareDocumen => 20 10 0
document.head.compareDocumentPosition(b) + ' ' + b.compareDocumentPosition(document.head) => 4 2
(b.compareDocumentPosition(document.createElement('p')) & 33) => 33
b.compareDocumentPosition(null) => TypeError: Failed to execute 'compareDocumentPosition' on 'Node': parameter 1 is not of type 'Node'.
b.lookupNamespaceURI('') + b.lookupNamespaceURI(null) + b.lookupNamespaceURI('xml') + b.lo => http://www.w3.org/1999/xhtmlhttp://www.w3.org/1999/xhtmlhttp://www.w3.org/XML/1998/namespacenull
document.lookupNamespaceURI(null) => http://www.w3.org/1999/xhtml
b.lookupPrefix('http://www.w3.org/1999/xhtml') => null
b.isDefaultNamespace('http://www.w3.org/1999/xhtml') + '' + b.isDefaultNamespace('') + b.i => truefalsefalse
document.createDocumentFragment().lookupNamespaceURI(null) => null
(() => { window.ran = 0; const s = document.createElement('script'); s.textContent = 'wind => 0 1 1
(() => { window.ran = 0; b.innerHTML = '<script>window.ran++<' + '/script>'; const s = b.f => 0
(() => { window.ran = ''; const f = document.createDocumentFragment(); for (const t of 'ab => ab
(() => { const m = document.createElement('div'); m.innerHTML = '<p>1</p><p>2</p><p>3</p>' => <p>2</p>
(() => { const m = document.createElement('div'); m.innerHTML = '<p>1</p><p>2</p><p>3</p>' => 
(() => { const m = document.createElement('select'); m.append(new Option('a'), new Option( => 1<option>b</option>
Node.prototype.appendChild.call(b, p) === p => true
Element.prototype.append.call({}, p) => TypeError: Illegal invocation
b.append.name + b.append.length => append0
document.prepend('x') => HierarchyRequestError: Failed to execute 'prepend' on 'Document': Nodes of type '#text' may not be inserted inside nodes of type '#document'.
document.replaceChildren.name => replaceChildren
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_tree.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS tree of a page')


if __name__ == '__main__':
    main()
