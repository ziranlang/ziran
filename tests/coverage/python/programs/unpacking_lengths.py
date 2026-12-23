# Covers: syntax.comprehension syntax.unpacking
g = [(1, 2, 3), (4, 5, 6)]
print([a for a, _, _ in g], {b: _ for _, b, _ in g}, list(_ for _, _, _ in g), [f() for f in [lambda: _ for _, _, _ in g]])
def bad(f):
    try: print(f())
    except (ValueError, TypeError) as e: print(type(e).__name__, e)
bad(lambda: [a for a, b in g]); bad(lambda: [a for a, b, c, d in g]); bad(lambda: [a for a, b in [5]]); bad(lambda: [a for a, *b in [()]]); bad(lambda: [(a, b) for a, *b in g])
def loop():
    for a, b in g: pass
bad(loop)
def two():
    a, b = g[0]
bad(two)
print([(x, y) for x, (y, _) in [(1, (2, 3))]])
import itertools
x = [1, 2]; x[1], x[0] = x; print(x)
def cnt():
    a, b = itertools.count()
bad(cnt)
class It:
    def __iter__(self): return iter((7, 8))
p, q = It(); print(p, q); (p, q), *r = 'ab', 3, 4; print(p, q, r)
a, b = {'k': 1, 'l': 2}; print(a, b); a, *b = 'xyz'; print(a, b); [a, b] = {3: 4}.items().__iter__().__next__(); print(a, b)
bad(lambda: (lambda: [0 for a, b in [None]])())
a, b = b, a; print(a, b)
