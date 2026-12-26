#!/usr/bin/env python3
"""Check the prototypes of the classes that the HTML host makes."""
from js_json_adapter import run

EXPECTED = '''Event true true true
CustomEvent true true true
PointerEvent true true true
EventTarget true true true
URL true true true
URLSearchParams true true true
Blob true true true
Response true true true
FormData true true true
AbortController true true true
MessageChannel true true true
MutationObserver true true true
DataTransfer true true true
BroadcastChannel true true true
Path2D true true true
DOMParser true true true
true,true,s,t one one false
true 2
TypeError
TypeError
TypeError
TypeError
TypeError
TypeError
true true true true true
true true true true true
AbortSignal TypeError Failed to construct 'AbortSignal': Illegal constructor
MessagePort TypeError Failed to construct 'MessagePort': Illegal constructor
false undefined null undefined undefined
true first first 1
true true true AbortError true
1 function
1 x true true
1 2
/p1 http://h/p true undefined
1 6
b
a=12
x
true false
false
true PointerEvent
true true true
false
false
true TimeoutError
true
true,7,true,true,true,true true
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/host_classes.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS prototypes of the host classes')


if __name__ == '__main__':
    main()
