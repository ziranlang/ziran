#!/usr/bin/env python3
"""The members of a page's window and of a worker's global object."""
from js_json_adapter import run

EXPECTED = r'''window.parseInt('5') + window.Math.max(1, 2) + self.Number('3') + frames.JSON.stringify([1 => 10[1]
new window.Map([[1, 2]]).size + new globalThis.Date(0).getTime() => 1
[window.Object === Object, window.Array === Array, window.Promise === Promise, window.cons => true,true,true,true,true,true
['Map', 'Math', 'console', 'escape', 'NaN', 'undefined', 'crypto', 'screen', 'scrollTo', ' => true,true,true,true,true,true,true,true,true,false
['Map', 'screen', 'parseFloat'].map((n) => window.hasOwnProperty(n)).join() => true,true,true
(() => { const d = Object.getOwnPropertyDescriptor(window, 'WeakMap'); return [typeof d.va => function,true,false,true
[window.NaN, window.Infinity, window.undefined].join() => NaN,Infinity,
(() => { const old = window.isNaN; window.isNaN = () => 'mine'; const got = window.isNaN(5 => minetrue
escape('ä b') + unescape('%E4%20b') => %E4%20bä b
window.encodeURIComponent('ä b') + window.decodeURI('%C3%A4') => %C3%A4%20bä
['NaN', 'undefined', 'Set'].map((n) => { const d = Object.getOwnPropertyDescriptor(window, => false,false,false|false,false,false|true,false,true
typeof window.TextEncoder + new window.TextEncoder().encode('ä').length => function2
Object.keys(window).includes('Map') => false
crypto.randomUUID().length + '' + /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3} => 36true
crypto.randomUUID() === crypto.randomUUID() => false
(() => { const a = new Uint32Array(4); return (crypto.getRandomValues(a) === a) + '' + a.s => truetruetrue
crypto.getRandomValues() => TypeError: Failed to execute 'getRandomValues' on 'Crypto': 1 argument required, but only 0 present.
crypto.getRandomValues(new Float32Array(1)) => TypeMismatchError: Failed to execute 'getRandomValues' on 'Crypto': The provided ArrayBufferView is of type 'Float32', which is not an integer array type.
crypto.getRandomValues(new Uint8Array(65537)) => QuotaExceededError: Failed to execute 'getRandomValues' on 'Crypto': The ArrayBufferView's byte length (65537) exceeds the number of bytes of entropy available via this API (65536).
crypto.getRandomValues(5) => TypeError: Failed to execute 'getRandomValues' on 'Crypto': parameter 1 is not of type 'ArrayBufferView'.
crypto.getRandomValues(new Uint8Array(0)).length => 0
window.crypto === crypto => true
[window.devicePixelRatio, scrollX, pageXOffset, scrollY, window.name, window.status, typeo => 1|0|0|0|||number|24|0|true|1|true
(() => { window.name = 5; const n = window.name; window.name = ''; return typeof n + n; }) => string5
[typeof window.alert, typeof window.prompt, typeof window.close, typeof window.focus, type => function,function,function,function,function,,
(() => { b.style.height = '3000px'; scrollTo(0, 100); const one = scrollY; scrollBy(0, 50) => 100,150,20,25,0,true,0
(() => { scrollTo(0, 70); return Math.round(visualViewport.pageTop) + '' + Math.round(b.ge => 701
(scrollTo(0, 0), 1) => 1
requestIdleCallback() => TypeError: Failed to execute 'requestIdleCallback' on 'Window': 1 argument required, but only 0 present.
requestIdleCallback(5) => TypeError: Failed to execute 'requestIdleCallback' on 'Window': parameter 1 is not of type 'Function'.
reportError() => TypeError: Failed to execute 'reportError' on 'Window': 1 argument required, but only 0 present.
typeof requestIdleCallback(() => 1) => number
cancelIdleCallback(12345) => undefined
error Uncaught RangeError: minetrue,idle false true true,scroll 30
Math object true,parseInt function true,console object true,crypto object true,Map function true,escape function true,TextEncoder function true,Object function true,JSON object true,isNaN function true
true,2.5,5,36,false
mine
undefined last
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_window.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS window of a page')


if __name__ == '__main__':
    main()
