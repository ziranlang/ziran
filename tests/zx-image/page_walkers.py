#!/usr/bin/env python3
"""Check tree walkers, node iterators and what a document makes."""
from js_json_adapter import run

EXPECTED = r'''(() => { const w = document.createTreeWalker(b); const out = []; while (w.nextNode()) out. => P,#text,#text,P,#text,I,#text,#comment
(() => { const w = document.createTreeWalker(b, NodeFilter.SHOW_TEXT); const out = []; let => 1,t,2,3,2,t,1
(() => { const w = document.createTreeWalker(b, NodeFilter.SHOW_ELEMENT, (n) => n.id === ' => 
(() => { const w = document.createTreeWalker(b, 1, { acceptNode(n) { return n.localName == => i,,,,divb,i,divb,divb
(() => { const w = document.createTreeWalker(b); w.currentNode = q; const f = (n) => n ? n => #text2,,I,#text3,,I,P,DIV
(() => { const w = document.createTreeWalker(b, 5, null); return [w.root === b, w.whatToSh => true,5,,true,[object TreeWalker],true
document.createTreeWalker(b).whatToShow => 4294967295
document.createTreeWalker() => TypeError: Failed to execute 'createTreeWalker' on 'Document': 1 argument required, but only 0 present.
document.createTreeWalker('x') => TypeError: Failed to execute 'createTreeWalker' on 'Document': parameter 1 is not of type 'Node'.
document.createTreeWalker(b, 1, 5) => TypeError: Failed to execute 'createTreeWalker' on 'Document': parameter 3 is not of type 'Object'.
document.createTreeWalker(b, -1).whatToShow => 4294967295
document.createTreeWalker(b, 1, {}).nextNode() => TypeError: Failed to execute 'nextNode' on 'TreeWalker': Failed to execute 'acceptNode' on 'NodeFilter': The provided callback is not callable.
document.createTreeWalker(b, 1, () => { throw new RangeError('no'); }).nextNode() => RangeError: no
(() => { const w = document.createTreeWalker(b, 1, () => { w.nextNode(); return 1; }); ret => InvalidStateError: Failed to execute 'nextNode' on 'TreeWalker': Filter function can't be recursive
document.createTreeWalker(b, 1, () => true).nextNode().id => p
document.createTreeWalker(b, 1, () => 'x').nextNode() => null
(() => { document.createTreeWalker(b).currentNode = 5; })() => TypeError: Failed to set the 'currentNode' property on 'TreeWalker': Failed to convert value to 'Node'.
(() => { const i = document.createNodeIterator(b, 5); const out = []; let n; while ((n = i => DIV,P,#text,#text,P,#text,I,#text,false,#text,I,#text,P,#text,#text,P,DIV,true,true,true,5,[object NodeIterator],
(() => { const m = document.createElement('div'); m.innerHTML = '<a></a><b><i></i></b><u>< => i,false,a,false,u,a,
(() => { const m = document.createElement('div'); m.innerHTML = '<a></a><b><i></i></b><u>< => u,true,i,false,i
[NodeFilter.SHOW_ALL, NodeFilter.SHOW_COMMENT, NodeFilter.FILTER_SKIP, typeof NodeFilter]. => 4294967295,128,3,function
document.importNode(q).outerHTML + document.importNode(q, true).outerHTML => <p id="q"></p><p id="q">2<i>3</i></p>
document.importNode(document) => NotSupportedError: Failed to execute 'importNode' on 'Document': The node provided is a document, which may not be imported.
document.adoptNode(document) => NotSupportedError: Failed to execute 'adoptNode' on 'Document': The node provided is of type '#document', which may not be adopted.
document.importNode() => TypeError: Failed to execute 'importNode' on 'Document': 1 argument required, but only 0 present.
document.importNode(5) => TypeError: Failed to execute 'importNode' on 'Document': parameter 1 is not of type 'Node'.
(() => { const x = document.createElement('p'); b.append(x); return (document.adoptNode(x) => truenull#document
(() => { const n = document.createProcessingInstruction('a', 'b c'); b.append(n); const ou => 7|a|a|b c|b c|b c|3|[object ProcessingInstruction]
document.createProcessingInstruction('1', 'b') => InvalidCharacterError: Failed to execute 'createProcessingInstruction' on 'Document': The target provided ('1') is not a valid name.
document.createProcessingInstruction('a', '?>') => InvalidCharacterError: Failed to execute 'createProcessingInstruction' on 'Document': The data provided ('?>') contains '?>'.
document.createCDATASection('x') => NotSupportedError: Failed to execute 'createCDATASection' on 'Document': This operation is not supported for HTML documents.
document.hasFocus() + '' + document.implementation.createHTMLDocument('').hasFocus() => truefalse
document.scrollingElement.localName => html
[document.referrer, document.currentScript.localName, document.lastModified.length, docume => |script|19|false|
/^\d\d\/\d\d\/\d{4} \d\d:\d\d:\d\d$/.test(document.lastModified) => true
(document.dir = 'rtl', document.documentElement.getAttribute('dir') + document.dir) => rtlrtl
(document.dir = '', document.bgColor = 'red', document.body.getAttribute('bgcolor') + docu => redred
(document.body.removeAttribute('bgcolor'), document.bgColor) => 
(() => { const d = document.implementation.createDocument('http://www.w3.org/2000/svg', 's => 9|image/svg+xml|svg|http://www.w3.org/2000/svg||[object XMLDocument]|1.0|1|
document.implementation.createDocument(null, '').childNodes.length + document.implementati => 0application/xml
document.implementation.createDocument('') => TypeError: Failed to execute 'createDocument' on 'DOMImplementation': 2 arguments required, but only 1 present.
(() => { const t = document.implementation.createDocumentType('html', 'pub', 'sys'); const => html|pub|sys|10|html|true|a|true
document.implementation.hasFeature() + '' + (document.implementation === document.implemen => truetrue
document.implementation.createHTMLDocument('T').title => T
document.doctype + '' + document.implementation.createHTMLDocument().doctype.name => [object DocumentType]html
(() => { window.seen = []; const s = document.createElement('script'); s.id = 'in'; s.text => intrue
document.queryCommandSupported() => TypeError: Failed to execute 'queryCommandSupported' on 'Document': 1 argument required, but only 0 present.
[document.clear(), document.captureEvents(), document.releaseEvents()].join() => ,,
[document.pointerLockElement, document.pictureInPictureElement, document.wasDiscarded, doc => ||false||false|
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_walkers.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS walkers and documents of a page')


if __name__ == '__main__':
    main()
