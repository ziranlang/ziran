# Covers: builtin.zip builtin.enumerate builtin.map builtin.filter builtin.reversed stdlib.itertools
# Calls: stdlib.collections.OrderedDict.items stdlib.itertools.chain stdlib.itertools.combinations stdlib.itertools.combinations_with_replacement stdlib.itertools.count stdlib.itertools.groupby stdlib.itertools.islice stdlib.itertools.permutations stdlib.itertools.product stdlib.itertools.repeat stdlib.itertools.tee
from collections import OrderedDict, defaultdict, deque, Counter, namedtuple
import itertools as I
def t(f):
    try: print(f())
    except Exception as e: print(type(e).__name__, e)
od = OrderedDict([(1, 2), (3, 4)]); d = {1: 2, 3: 4}
for x in (od, d, d.items(), d.values(), d.keys(), od.items(), defaultdict(int, d), Counter("ab"), deque([1, 2]), range(5), range(0, 10, 3), range(0), "añ", b"ab", (1, 2), namedtuple("P", "a b")(1, 2)):
    t(lambda: list(reversed(x)))
t(lambda: reversed({1, 2})); t(lambda: reversed(5)); t(lambda: reversed(x for x in [1]))
class S:
    def __len__(self): return 3
    def __getitem__(self, i): return i * 10
class It:
    def __init__(self): self.n = 0
    def __iter__(self): return self
    def __next__(self):
        self.n += 1
        if self.n > 3: raise StopIteration
        return self.n
class Old:
    def __getitem__(self, i):
        if i > 2: raise IndexError
        return i
t(lambda: list(reversed(S())))
t(lambda: list(zip(It(), S())) if False else list(zip(It(), "abcd")))
t(lambda: list(I.chain(It(), "x", {1: 2}, {5})))
t(lambda: list(I.combinations(It(), 2)))
t(lambda: list(map(lambda a, b: a + b, It(), It())))
t(lambda: list(Old())); t(lambda: 2 in Old()); t(lambda: list(enumerate(Old(), 5)))
t(lambda: enumerate(5)); t(lambda: map(str, 5)); t(lambda: zip([1], 5)); t(lambda: filter(None, 5)); t(lambda: I.chain(5) and list(I.chain(5)))
l = [1, 2, 3]
for i, v in enumerate(l):
    if v == 2: l.append(9)
print(l)
for v in reversed(l):
    if v == 9: l.pop()
    print(v)
def gen():
    try:
        yield 1; yield 2
    finally: print("closed")
g = gen()
for x in g: break
print(next(g)); print(list(g))
print(list(enumerate("ab", start=1)), list(enumerate(iterable="a")))
print([a for a, (b, c) in enumerate(zip("ab", "cd"))])
print(sorted(zip([3, 1], "ab")), dict(enumerate("ab")), set(map(abs, [-1, 1])), tuple(zip()), max(map(len, ["a", "bb"])))
print(" ".join(map(str, l)), sum(x * y for x, y in zip([1, 2], [3, 4])), any(map(bool, [0, 1])))
x, *y = map(int, "123"); print(x, y)
print(list(zip(*[[1, 2], [3, 4]])), [*reversed([1, 2])], isinstance(zip(), zip), isinstance(map(str, []), map))
t(lambda: list(I.product("ab", repeat=2))); t(lambda: list(I.permutations([1, 2, 3], 2))); t(lambda: list(I.permutations([1, 2, 3])))
t(lambda: list(I.combinations_with_replacement("abc", 2))); t(lambda: list(I.product())); t(lambda: list(I.combinations("ab", 3)))
t(lambda: list(I.permutations("ab", 0)))
gs = I.groupby([1, 1, 2]); a = next(gs); b = next(gs); print(list(a[1]), list(b[1]))
t(lambda: list(I.count(1, 0.5)) if 0 else list(I.islice(I.count(1, 0.5), 3)))
t(lambda: list(I.repeat(1, -1))); t(lambda: list(I.repeat(1, None)) if 0 else 1)
a, b = I.tee(It()); print(next(a), list(b), list(a))
from collections.abc import Iterator, Iterable
z = zip([1]); print(type(z) is zip, isinstance(z, Iterator), isinstance(z, Iterable), type(z).__name__, isinstance(z, map), type(enumerate([])), isinstance(I.count(), Iterator), callable(zip))
