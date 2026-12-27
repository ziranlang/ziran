# Covers: stdlib.functools.cmp_to_key
import functools

def compare(left, right):
    return len(right) - len(left)

key = functools.cmp_to_key(compare)
print(sorted(['a', 'bee', 'c', 'tools', 'az'], key=key))
x, y = key('A'), key('xyz')
print(x.obj, y.obj, x < y, x <= y, x > y, x >= y, x == key('z'))
