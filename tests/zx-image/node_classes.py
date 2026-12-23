#!/usr/bin/env python3
"""Check the classes and own fields of a page's nodes, and the names its scripts share."""
from js_json_adapter import run

EXPECTED = '''HTMLDivElement,HTMLAnchorElement,HTMLUnknownElement,HTMLElement,HTMLElement,HTMLHeadingElement,HTMLTableCellElement,HTMLVideoElement
true,true,true,false
Text,Comment,DocumentFragment,HTMLDocument
true
true,true
[object HTMLBodyElement],[object HTMLDocument],1,3
true,true
BODY,true,false
true,true,x,y
TypeError,TypeError
1,2,foo+bar,true,true,,false
7,3,0
5,1,0
m,
abc<!--z-->,3,#text,#comment,
<p id="p"></p>,<p id="p">x<b>y</b><!--c--></p>,x,<template id="t"><i>in</i></template>,<template id="t"></template>,<i>in</i>
http://h/p,xhttp://h/p
<div lang="de" tabindex="1" draggable="true" hidden="" spellcheck="false" translate="no" popover="auto"></div>
<div></div>,false,-1,
<div hidden="until-found"></div>,<td colspan="3"></td>,<input maxlength="4">
true,false,a
true,true,true
n 1 o 1 own false function
2 function Document
4
true 2 false
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/node_classes.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS classes of the nodes of a page')


if __name__ == '__main__':
    main()
