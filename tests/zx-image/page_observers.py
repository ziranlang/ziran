#!/usr/bin/env python3
"""Check what the observers of a page learn."""
from js_json_adapter import run

EXPECTED = r'''{ childList: true } b.append('x', document.createElement('i')) => childList,DIV,2,0,P,,,,
{ childList: true } q.append('deep') => 
{ childList: true, subtree: true } q.append('deep'); q.firstChild.remove() => childList,P,1,0,#text,,,,; childList,P,0,1,,#text,,,
{ attributes: true } b.id = 'c'; b.id = 'b'; b.setAttribute('ID', 'b'); q.title = 'n' => attributes,DIV,0,0,,,id,,; attributes,DIV,0,0,,,id,,; attributes,DIV,0,0,,,id,,
{ attributes: true, attributeOldValue: true, subtree: true } b.title = 'one'; b.title = 'two'; b.removeAttribute('title'); b.removeAttribute('title'); q.classList.add('z') => attributes,DIV,0,0,,,title,,; attributes,DIV,0,0,,,title,,one; attributes,DIV,0,0,,,title,,two; attributes,P,0,0,,,class,,
{ attributeFilter: ['title', 'lang'] } b.title = 'x'; b.dir = 'rtl'; b.lang = 'de'; b.removeAttribute('title') => attributes,DIV,0,0,,,title,,; attributes,DIV,0,0,,,lang,,; attributes,DIV,0,0,,,title,,
{ attributeOldValue: true } b.lang = 'fr' => attributes,DIV,0,0,,,lang,,de
{ characterData: true, subtree: true } p.firstChild.data = '9'; p.firstChild.appendData('8') => characterData,#text,0,0,,,,,; characterData,#text,0,0,,,,,
{ characterDataOldValue: true, subtree: true } p.firstChild.data = '7'; p.firstChild.nodeValue = '6'; p.firstChild.splitText(0) => characterData,#text,0,0,,,,,98; characterData,#text,0,0,,,,,7; characterData,#text,0,0,,,,,6
{ childList: true, attributes: true, characterData: true, subtree: true } b.innerHTML = '<p id=p>1</p>t<p id=q>2</p>' => childList,DIV,3,5,,,,,
{ childList: true, subtree: true } b.firstChild.replaceWith(b.lastChild) => childList,DIV,0,1,#text,,,,; childList,DIV,1,1,,#text,,,
{ childList: true, subtree: true } b.textContent = 'only' => childList,DIV,1,2,,,,,
{ childList: true, subtree: true } b.normalize(); b.append(''); b.normalize() => childList,DIV,1,0,#text,,,,; childList,DIV,0,1,#text,,,,
{}  => TypeError: Failed to execute 'observe' on 'MutationObserver': The options object must set at least one of 'attributes', 'characterData', or 'childList' to true.
{ subtree: true }  => TypeError: Failed to execute 'observe' on 'MutationObserver': The options object must set at least one of 'attributes', 'characterData', or 'childList' to true.
undefined  => TypeError: Failed to execute 'observe' on 'MutationObserver': The options object must set at least one of 'attributes', 'characterData', or 'childList' to true.
{ attributes: false, attributeOldValue: true }  => TypeError: Failed to execute 'observe' on 'MutationObserver': The options object may only set 'attributeOldValue' to true when 'attributes' is true or not present.
{ characterData: false, characterDataOldValue: true }  => TypeError: Failed to execute 'observe' on 'MutationObserver': The options object may only set 'characterDataOldValue' to true when 'characterData' is true or not present.
{ childList: 0, attributes: 1 } b.id = 'b' => attributes,DIV,0,0,,,id,,
Failed to execute 'observe' on 'MutationObserver': 1 argument required, but only 0 present.
Failed to execute 'observe' on 'MutationObserver': parameter 1 is not of type 'Node'.
Failed to construct 'MutationObserver': 1 argument required, but only 0 present.
Failed to construct 'MutationObserver': parameter 1 is not of type 'Function'.
1[object MutationObserver]truefunction
end
one childList,DIV,1,0,#text,,,,true
two attributes,DIV,0,0,,,id,,; attributes,HEAD,0,0,,,title,,; childList,DIV,1,0,,,,,; attributes,DIV,0,0,,,id,,
promise
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_observers.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS observers of a page')


if __name__ == '__main__':
    main()
