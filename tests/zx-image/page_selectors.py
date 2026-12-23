#!/usr/bin/env python3
"""Check what the selectors of a page find, and which style rules apply."""
from js_json_adapter import run

EXPECTED = r'''"main p, main p.a" p.3 p p.9 p.5
"main>p" p.3 p p.9 p.5
"p + p" p p.9 p.5
"p ~ p" p p.9 p.5
"p.a.b" p.3
"P.a" p.3
"p:not(.a, .c)" p p.5
"p:is(.a, .c) i" i
"p:where(.a)" p.3
":is()" 
":is(p, ::before)" p.3 p p.9 p.5
"[title]" p.3
"[title~=y]" p.3
"[title='X y']" 
"[title='X y' i]" p.3
"[type=checkbox]" #i2
"[data-n|=a]" b
"[title^='x ']" p.3
"[title$=y]" p.3
"[title*=' ']" p.3
"[title*='']" 
"[class]" p.3 p.9 p.5 li.1 li.1
"li:nth-child(odd)" li li li
"li:nth-child(2n of .k)" li.1
"li:nth-last-child(-n+2)" li.1 li
"li:nth-of-type(3)" li
"li:first-child" li
"li:last-child" li
"p:only-child" 
"i:only-child" i
"p:first-of-type" p.3
"summary:only-of-type" summary
"p:empty" p.9 p.5
":root" html
":root > body main" #top
"main:lang(de)" #top
"i:lang(DE)" i
"i:lang(en)" 
"span:dir(rtl)" #:r1:
"p:dir(ltr)" p.3 p p.9 p.5
"main:has(> p > i)" #top
"p:has(+ ul)" p.5
"li:has(~ .k)" li li.1 li
"p:has(i, b)" p.3
"input:disabled" #i1
"input:enabled" #l #i2 #i3 #i4 #i5
"input:checked" #i2
"option:checked" option
":required" #i3
"input:optional" #l #i1 #i2 #i4 #i5
"input:invalid" #i3 #i4
"input:valid" #l #i2 #i5
":out-of-range" #i4
":in-range" 
":placeholder-shown" #i5
"textarea:read-only" #t
"input:read-write" #l #i3 #i4 #i5
"button:default" #b1
"a:link" a
"a:any-link" a
"details:open" details
"x-y:defined" 
"p:defined" p.3 p p.9 p.5
"p:hover" 
"p::before" 
"p:before" 
"linearGradient" #g
"lineargradient" #g
"#\\:r1\\:" #:r1:
".md\\:flex" p.9
"#\\67" #g
"*|p.a" p.3
"|p.a" 
"main /* c */ > ul" ul
" ul " ul
"ul\n li" li li.1 li li.1 li
"p>i+b" 
"" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': The provided selector is empty.
"p," SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p,' is not a valid selector.
",p" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': ',p' is not a valid selector.
"p > " SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p > ' is not a valid selector.
"> p" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': '> p' is not a valid selector.
"p >> i" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p >> i' is not a valid selector.
"p..a" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p..a' is not a valid selector.
"#1" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': '#1' is not a valid selector.
"p:nope" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p:nope' is not a valid selector.
"p::nope" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p::nope' is not a valid selector.
"[a=]" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': '[a=]' is not a valid selector.
"[a" 
"p:not()" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p:not()' is not a valid selector.
"p:nth-child(x)" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p:nth-child(x)' is not a valid selector.
"p:nth-child()" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p:nth-child()' is not a valid selector.
"a|b" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'a|b' is not a valid selector.
"p || i" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p || i' is not a valid selector.
"p{}" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p{}' is not a valid selector.
"p:has(:has(i))" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': 'p:has(:has(i))' is not a valid selector.
"!" SyntaxError: Failed to execute 'querySelectorAll' on 'Document': '!' is not a valid selector.
ul,ul,,true,false
4,4,1
0,b,0
SyntaxError: Failed to execute 'matches' on 'Element': 'li:' is not a valid selector.
SyntaxError: Failed to execute 'closest' on 'Element': '..' is not a valid selector.
SyntaxError: Failed to execute 'querySelector' on 'DocumentFragment': '[' is not a valid selector.
p rgb(4, 5, 6) block rgb(5, 5, 5)
p rgb(7, 8, 9) block rgb(5, 5, 5)
i rgb(2, 2, 2) inline rgb(2, 2, 2)
p rgb(9, 9, 9) block rgb(3, 3, 3)
b rgb(6, 6, 6) inline rgb(6, 6, 6)
li rgb(0, 0, 0) list-item rgb(0, 0, 0)
li rgb(0, 0, 0) none rgb(0, 0, 0)
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_selectors.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS selectors of a page')


if __name__ == '__main__':
    main()
