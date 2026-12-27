# Covers: Yield YieldFrom builtin.frozenset
# Calls: stdlib.types.GeneratorType.send stdlib.types.GeneratorType.throw stdlib.types.GeneratorType.close
def t(f, *a):
    try: print(f(*a))
    except BaseException as e: print(type(e).__name__, e, e.args)
def avg():
    total, n = 0, 0
    value = None
    while True:
        got = yield value
        print("got", got)
        if got is None: return "end"
        total += got; n += 1; value = total / n
g = avg()
print(next(g), g.send(10), g.send(20))
t(g.send, None)
t(next, g)
def catcher():
    while True:
        try: x = yield 1
        except ValueError as e: print("caught", e)
        except GeneratorExit: print("exit"); raise
        finally: print("fin")
g = catcher(); next(g)
print(g.throw(ValueError("a")), g.throw(ValueError))
t(g.throw, KeyError("k"))
g = catcher(); next(g); g.close(); g.close(); t(next, g)
def bad():
    try: yield 1
    except GeneratorExit: yield 2
g = bad(); next(g); t(g.close)
g = bad(); g.close(); t(next, g)
def sub():
    try:
        a = yield "s1"; print("sub", a); b = yield "s2"; print("sub", b)
    finally: print("sub fin")
    return 7
def outer():
    r = yield from sub()
    print("r", r)
    yield r
g = outer(); print(next(g), g.send("x"), g.send("y")); g.close()
g = outer(); next(g); g.close()
def ret():
    return 5
    yield
try: next(ret())
except StopIteration as e: print(e.value)
g = (x * 2 for x in [1, 2]); print(next(g)); g.close(); print(list(g))
class C:
    def close(self): return "closed"
    def send(self, x): return x
print(C().close(), C().send(3))
send = avg().send
t(send, None)
def echo():
    while 1: print((yield))
g = echo(); next(g); g.send(1); next(g)
from contextlib import contextmanager
@contextmanager
def cm():
    print("in")
    try: yield 1
    except KeyError: print("ke")
    finally: print("out")
with cm() as v: raise KeyError(v)
k = {1: 2, 5: 6}.keys()
print(sorted({1, 3} & k), sorted(k & "ab"), sorted(map(str, k ^ "ab")), sorted([1, 9] | k), sorted({1: 1, 9: 9} - k))
t(lambda: 5 & k); t(lambda: k | None); t(lambda: k & 5)
print({1} in {frozenset([1])}, {2} in {5})
s = {frozenset([1]), 5}; s.discard({1}); print(s); t(s.remove, {3})
