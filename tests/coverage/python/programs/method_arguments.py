# Covers: builtin.list builtin.tuple builtin.dict builtin.len builtin.bool
# Wrong argument counts of list, tuple, dict and str methods, and what __bool__ and __len__ may return.
def t(f):
    try: print('ok', f())
    except Exception as e: print(type(e).__name__, e)
class NB:
    def __bool__(self): return 1
class NL:
    def __len__(self): return -1
class NS:
    def __len__(self): return 'x'
class G:
    def __bool__(self): return False
t(lambda: [].append())
t(lambda: [].append(1, 2))
t(lambda: [].pop(1, 2))
t(lambda: [1].insert(1))
t(lambda: [].extend())
t(lambda: [].remove())
t(lambda: [].index())
t(lambda: [].count())
t(lambda: [].reverse(1))
t(lambda: [].clear(1))
t(lambda: [].copy(1))
t(lambda: (1, 2).append(1))
t(lambda: (1, 2).foo)
t(lambda: 'a'.append(1))
t(lambda: {}.append(1))
t(lambda: (5).append(1))
t(lambda: None.append(1))
t(lambda: {}.get())
t(lambda: {}.keys(1))
t(lambda: 'a'.upper(1))
t(lambda: bool(NB()))
t(lambda: not NB())
t(lambda: 1 if NB() else 2)
t(lambda: NB() and 3)
t(lambda: NB() or 3)
t(lambda: bool(NL()))
t(lambda: bool(NS()))
t(lambda: 1 if G() else 2)
def w():
    x = []
    while NB():
        x.append(1)
        if len(x) > 2: break
    return x
t(w)
class T(tuple): pass
class L(list): pass
class M(dict): pass
for o, ms in (([], 'append extend insert pop remove index count sort reverse copy clear'), ((), 'index count append remove copy clear pop sort'), ({}, 'get setdefault pop popitem clear copy keys values items fromkeys __getitem__ __contains__ __setitem__ __delitem__ __len__ __iter__ __eq__'), ('a', 'upper lower')):
    for m in ms.split():
        for a in ((), (1, 2, 3, 4)):
            t(lambda: str(getattr(o, m)(*a)).split(' at ')[0])
t(lambda: [].append(object=1))
t(lambda: [].index(x=1))
t(lambda: [].reverse(x=1))
t(lambda: {}.get(x=1))
t(lambda: {}.keys(x=1))
t(lambda: L().append())
t(lambda: L([1]).pop(1, 2, 3))
t(lambda: T().append(1))
t(lambda: M().get())
class I:
    def __index__(self): return 3
class LI:
    def __init__(self, v): self.v = v
    def __len__(self): return self.v
for v in (I(), True, 1.5, None, 0, -3, 2**40):
    t(lambda: len(LI(v)))
    t(lambda: bool(LI(v)))
x = [3, 1, 2]; x.insert(1, 9); x.append(4); x.extend((5, 6)); print(x, x.pop(), x.pop(0), x.index(2), x.count(4)); x.remove(9); x.reverse(); print(x, x.copy()); x.clear(); print(x)
for n in 'pop sort append reverse index'.split():
    for o in ((1, 2), [1], 'ab', (1).__class__, range(3)):
        try: v = getattr(o, n); print(n, type(o).__name__, 'has', hasattr(o, n), callable(v))
        except AttributeError as e: print(n, hasattr(o, n), e)
x = (3, 1)
for f in (lambda: x.pop, lambda: x.sort, lambda: x.pop(), lambda: x.sort(), lambda: x.reverse()):
    try: print('ok', f())
    except AttributeError as e: print(e)
class L2(list): pass
class T2(tuple): pass
for f in (lambda: [].sort(1), lambda: [].sort(1, 2, 3), lambda: [].sort(1, key=2), lambda: L().append(), lambda: L().append(1, 2), lambda: L().insert(1), lambda: L([1]).pop(1, 2), lambda: L().extend(), lambda: L().remove(), lambda: L().reverse(1), lambda: L().clear(1), lambda: L().index(), lambda: L().count(), lambda: L().sort(1), lambda: T().pop(), lambda: T().index(), lambda: list.append([1]), lambda: getattr((1,), 'pop', 'none')):
    try: print('ok', f())
    except Exception as e: print(type(e).__name__, e)
