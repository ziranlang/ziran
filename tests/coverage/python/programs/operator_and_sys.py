# Covers: stdlib.operator stdlib.sys.float_info stdlib.sys.maxunicode stdlib.sys.stdout
# Calls: stdlib.sys.exc_info stdlib.sys.getrecursionlimit stdlib.sys.intern
import operator as o, sys
from operator import *
class V:
    def __init__(self, x): self.x = x
    def __add__(self, b): return V(self.x + b.x)
    def __lt__(self, b): return self.x < b.x
    def __index__(self): return self.x
    def __matmul__(self, b): return 'mm'
    def m(self, *a, **k): return a, k
def t(n, f):
    try: print(n, f())
    except Exception as e: print(n, type(e).__name__, e)
t(1, lambda: (add(1, 2.0), add('a', 'b'), add([1], [2]), add(V(1), V(2)).x, sub(3, 1), mul(2, 3), mul('a', 3), truediv(4, 2), floordiv(7, 2), mod(7, 3), mod('%s', 5), pow(2, 3), neg(2), pos(2), abs(-3), matmul(V(1), 2)))
t(2, lambda: (lt(1, 2), le(1, 1), eq(1, 1.0), ne(1, 2), gt(1, 2), ge(2, 2), lt(V(1), V(2)), lt('a', 'b'), eq([1], [1]), not_([]), truth([1]), is_(None, None), is_not(1, None)))
t(3, lambda: (and_(6, 3), or_(6, 3), xor(6, 3), inv(5), invert(5), lshift(1, 4), rshift(16, 2), or_({1}, {2}), or_({'a': 1}, {'b': 2}), and_(True, False)))
t(4, lambda: (concat([1], [2]), contains([1, 2], 2), countOf([1, 1.0, 2], 1), indexOf([1, 2], 2), getitem([1, 2], 1), getitem({'a': 1}, 'a'), getitem([1, 2, 3], slice(1, None)), index(V(5)), index(True), length_hint([1, 2])))
def s():
    a = [1, 2, 3]; setitem(a, 0, 9); delitem(a, 1); d = {'x': 1}; setitem(d, 'y', 2); delitem(d, 'x'); return a, d, iadd(a, [4]), a, iadd(1, 2), ior({1}, {2}), imul([1], 2), isub(3, 1), itruediv(3, 2)
t(5, s)
t(6, lambda: (itemgetter(1)([1, 2]), itemgetter(0, 2)('abc'), itemgetter('a')({'a': 1.0}), itemgetter(-1)([1, 2]), itemgetter(slice(0, 2))([1, 2, 3]), attrgetter('x')(V(3)), attrgetter('x', 'x')(V(3)), attrgetter('x.real')(V(3)), methodcaller('upper')('ab'), methodcaller('m', 1, k=2)(V(1)), methodcaller('split', ',')('a,b')))
t(7, lambda: o.index(2.0)); t(8, lambda: add(1, 'a')); t(9, lambda: itemgetter(5)([1])); t(10, lambda: attrgetter('q')(V(1))); t(11, lambda: indexOf([1], 3)); t(12, lambda: concat(1, 2)); t(13, lambda: itemgetter()); t(14, lambda: truediv(1, 0)); t(15, lambda: call(max, 1, 2)); t(16, lambda: sorted([(2, 1), (1, 5)], key=itemgetter(1))); t(17, lambda: (o.__add__(1, 2), o.__lt__(1, 2)))
t(18, lambda: lt([1.0], [2]))
print('a', end=''); print('b', end='|'); print(); print('x', 'y', sep='', end='\n\n'); print(1, 2, file=sys.stdout); print('no', end='', flush=True); print()
sys.stdout.write('raw\n'); print(sys.stdout.write('é\n')); sys.stdout.writelines(['a', 'b\n']); sys.stdout.flush()
print(sys.maxsize, sys.byteorder, sys.maxunicode, sys.version_info[:2], sys.version_info >= (3, 8), sys.version_info.major, sys.float_info.max, sys.float_info.epsilon, sys.getrecursionlimit(), sys.exc_info(), sys.intern('a'))
import io
old, sys.stdout = sys.stdout, io.StringIO(); print('hidden'); got = sys.stdout.getvalue(); sys.stdout = old; print(repr(got))
try: 1 / 0
except ZeroDivisionError: print(sys.exc_info()[0], sys.exc_info()[1])
print(sys.stdout.isatty() in (True, False), sys.stdout.encoding, sys.stdout.name, sys.stderr.name); print('end', end='')
