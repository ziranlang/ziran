# Many random operations, so that the containers use and update their key index.
from collections import OrderedDict, defaultdict, Counter
from functools import lru_cache
from decimal import Decimal
import datetime
keys = list(range(12)) + ["a", "b", "1", "", (1, 2), (1.0, 2), ("a", (1,)), ("a", "1"), ("a1",), None, 2.0, True, 0.5, (0.5, None), Decimal(3), Decimal("0.5"), 2 ** 70, float(2 ** 70), datetime.date(2020, 1, 1), "\x01n", "\x01sa", ("a", 1), (2 ** 70,)]
seed = 7
def rnd(n):
    global seed
    seed = (seed * 1103515245 + 12345) % 2147483648
    return seed // 65536 % n
def run(d, steps, name):
    log = []
    for i in range(steps):
        k = keys[rnd(len(keys))]
        op = rnd(8)
        if op < 3: d[k] = i
        elif op == 3: log.append(d.pop(k, "none"))
        elif op == 4: log.append((k in d, d.get(k)))
        elif op == 5 and name == "od" and k in d: d.move_to_end(k, last=rnd(2) == 1)
        elif op == 6 and name == "od" and len(d) > 3: log.append(str(d.popitem(last=rnd(2) == 1)[1]))
        elif op == 7: log.append(d.setdefault(k, -i))
        if i % 97 == 96: d.clear()
    return log, [str(k) for k in d.keys()], list(d.values())
print("od =>", run(OrderedDict(), 1500, "od"))
print("dd =>", run(defaultdict(int), 1500, "dd"))
calls = []
@lru_cache(maxsize=9)
def f(*a):
    calls.append(str(a))
    return len(calls)
print("lru =>", [f(keys[rnd(len(keys))], 0) for i in range(600)], len(calls), tuple(f.cache_info()))
@lru_cache(maxsize=None)
def fib(n): return n if n < 2 else fib(n - 1) + fib(n - 2)
print("fib =>", fib(90), tuple(fib.cache_info()))
@lru_cache
def kw(a, b=1): return a + b
print("keywords =>", kw(1), kw(1, b=2), kw(1, b=2), tuple(kw.cache_info()))
c = Counter(rnd(30) for i in range(500)); c.update(range(5)); c.subtract({1: 3}); print("counter =>", sorted(c.items()))
