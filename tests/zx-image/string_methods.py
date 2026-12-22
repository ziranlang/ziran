#!/usr/bin/env python3
"""Check string methods against Node's output, natively and on the web, and that
programs with ordinary operands don't link the conversion functions."""
from number_methods import compare, ordinary

ORDINARY = '''const text: string = " Ziran runs ";
const from: number = 2;
console.log(text.trim().slice(from, -1), text.indexOf("r", from), text.split(" ").length);
console.log(`${from}|${text}`, text.startsWith("Z", 1), "ab".padStart(4, "-").toUpperCase());
'''

if __name__ == '__main__':
    ordinary('string', compare('string'), ORDINARY,
             'ran run 3 4\n2| Ziran runs  true --AB\n')
