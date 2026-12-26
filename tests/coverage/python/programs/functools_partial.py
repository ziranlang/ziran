# Covers: stdlib.functools
# Calls: stdlib.functools.partial stdlib.functools.partialmethod
import functools
from functools import partial
def f(a, b=2, *c, k=0, **kw): return (a, b, c, k, sorted(kw.items()))
p = partial(f, 1, k=5)
print(p.func is f, p.args, p.keywords, p(3), p(3, 4, k=6, z=1), type(p), isinstance(p, partial), callable(p))
q = partial(p, 7, z=8); print(q.func is f, q.args, q.keywords, q())
print(partial(int, base=2)('101'), partial(print, 'a', sep='-').keywords, partial(int, base=2))
print(repr(partial(max, 1, 2)), str(partial(len)), list(map(partial(pow, 2), [1, 2, 3])))
class C:
    def m(self, *a): return (type(self).__name__, a)
    n = functools.partialmethod(m, 1, 2)
    s = staticmethod(partial(max, 3))
print(C().n(3), C.s(9), C().s(1))
p.note = 'x'; print(p.note, p.__dict__, hasattr(p, '__name__'))
for bad in (lambda: partial(), lambda: partial(3)):
    try: print(bad())
    except (TypeError, AttributeError) as e: print(type(e).__name__, e)
class P(partial): pass
r = P(f, 1); print(type(r).__name__, r(2), isinstance(r, partial), f'{r.args}')
print(partial(f, 1) == partial(f, 1), p == p, len({p, p}))
print(sorted([3, 1, 2], key=partial(lambda s, x: s * x, -1)), functools.reduce(partial(lambda k, a, b: a + b + k, 1), [1, 2, 3]))
