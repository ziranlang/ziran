#!/usr/bin/env python3
"""Check array methods against Node's output, natively and on the web, and that
programs with ordinary arrays don't link the language's functions."""
from number_methods import compare, ordinary

ORDINARY = '''const list: number[] = [3, 1, 2];
const from: number = 1;
list.push(5, ...[4]);
console.log(list.slice(from).sort((a, b) => a - b).join("-"), list.indexOf(5, from), list.includes(9));
const twice = list.map((x) => x * 2).filter((x) => x > 4), first = list.shift();
for (const [i, x] of twice.entries()) console.log(i, x, first, twice.concat([1], from).length);
const history: number[] = [];
for (let i = 0; i < 87833; i++) history.push(i);
for (const count of [0, 8, 9, 87832]) {
  const copy = history.slice(1, count + 1);
  const last = copy.length ? copy[copy.length - 1] : 0;
  copy.push(-1);
  copy.push(-2);
  copy[0] = -3;
  console.log(last, copy.length, copy[count + 1], history[1], history.length);
}
'''

if __name__ == '__main__':
    ordinary('array', compare('array'), ORDINARY,
             '1-2-4-5 3 false\n0 6 3 5\n1 10 3 5\n2 8 3 5\n'
             '0 2 -2 1 87833\n8 10 -2 1 87833\n9 11 -2 1 87833\n87832 87834 -2 1 87833\n')
