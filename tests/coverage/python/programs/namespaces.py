# Covers: builtin.globals builtin.dir builtin.vars builtin.__import__ stdlib.importlib
import importlib
A = 1
def f(): return 1
g = globals()
print(g['A'], 'f' in g, g['f'](), g['__name__'])
g['B'] = 7
print(B)
globals()['A'] = 3
print(A)
def h():
    q = 1; r = 2
    return locals()
print(h())
print(sorted(k for k in globals() if not k.startswith('_')))
import math
class A:
    c = 1
    def __init__(self): self.i = 1
    def m(self): pass
class B(A):
    def n(self): pass
print([k for k in dir(B()) if k[:2] != '__'], [k for k in dir(B) if k[:2] != '__'])
print('sin' in dir(math), 'append' in dir([]), 'upper' in dir(''), 'keys' in dir({}), 'bit_length' in dir(1))
print(dir([])[-5:], len(dir('')))
class D:
    def __dir__(self): return ['z', 'a']
print(dir(D()), vars(A()), sorted(k for k in vars(A) if k[:2] != '__'))
print([k for k in dir() if k[:2] != '__'])
try:
    import nothere
except ImportError as e: print(type(e).__name__, e)
try:
    from math import nothing
except ImportError as e: print(e)
def late():
    import math as m
    from json import dumps
    return m.floor(2.5), dumps([1])
print(late(), importlib.__name__)
g = globals()
g.update(C1=1, C2=2)
print(C1 + C2, 'C1' in g, g.pop('C1'), 'C1' in g, type(g), isinstance(g, dict))
try: C1
except NameError as e: print(e)
print(__import__("math").floor(2.5))
