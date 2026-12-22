#!/usr/bin/env python3
"""Check typed array methods against Node's output, natively and on the web, and that
programs with ordinary typed arrays don't link the language's functions."""
from number_methods import compare, ordinary

ORDINARY = '''const bytes = new Uint8Array([5, 1, 4, 2]);
const from: number = 1;
bytes.set([7, 8], 2);
console.log(bytes.slice(from).join("-"), bytes.subarray(from, 3).length, bytes.indexOf(7, from), bytes.includes(9));
const twice = bytes.map((x) => x * 2).filter((x) => x > 4);
for (const [i, x] of twice.entries()) console.log(i, x, bytes.at(-1), twice.fill(3, 2).length);
'''

if __name__ == '__main__':
    ordinary('typed-array', compare('typed-array'), ORDINARY,
             '1-7-8 2 2 false\n0 10 8 3\n1 14 8 3\n2 3 8 3\n')
