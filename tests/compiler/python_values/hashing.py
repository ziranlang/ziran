from collections import Counter, OrderedDict, defaultdict, ChainMap
from functools import lru_cache
import itertools
def show(name, f):
    try: r = repr(f())
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, "=>", r)
@lru_cache
def f(x): return 1
class E:
    def __eq__(self, o): return True
bad = {"list": [1], "dict": {1: 2}, "set": {1}, "nested": (1, [2]), "eq": E(), "bytearray": bytearray(b"a")}
def od(k, d):
    d[k] = 1
    return len(d)
for n, k in bad.items():
    show(n + " dict", lambda: len({k: 1}))
    show(n + " assign", lambda: od(k, {}))
    show(n + " get", lambda: {1: 2}.get(k))
    show(n + " index", lambda: {1: 2}[k])
    show(n + " in", lambda: k in {1: 2})
    show(n + " pop", lambda: {1: 2}.pop(k, 0))
    show(n + " setdefault", lambda: {1: 2}.setdefault(k, 0))
    show(n + " set", lambda: len({k}))
    show(n + " set()", lambda: len(set([k])))
    show(n + " add", lambda: set().add(k))
    show(n + " in set", lambda: k in {5})
    show(n + " discard", lambda: {5}.discard(k))
    show(n + " fromkeys", lambda: len(dict.fromkeys([k])))
    show(n + " counter", lambda: len(Counter([k])))
    show(n + " counter get", lambda: Counter()[k])
    show(n + " od", lambda: od(k, OrderedDict()))
    show(n + " dd", lambda: od(k, defaultdict(int)))
    show(n + " lru", lambda: f(k))
    show(n + " hash", lambda: hash(k))
    show(n + " comp", lambda: len({x: 1 for x in [k]}))
