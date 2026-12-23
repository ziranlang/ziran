# Covers: stdlib.warnings
import warnings
def old(n):
    warnings.warn(f'old {n}', DeprecationWarning, stacklevel=2)
    return n
with warnings.catch_warnings(record=True) as w:
    for i in range(3): warnings.warn('same')
    warnings.warn('same')
    warnings.warn(RuntimeWarning('ready'))
    print([(str(x.message), x.category.__name__, x.lineno) for x in w])
    old(1)
    old(2)
    for i in range(2): old(3)
    print([(str(x.message), x.lineno) for x in w[3:]], w[0].filename.endswith('.py'))
with warnings.catch_warnings(record=True) as w:
    warnings.simplefilter('once'); warnings.filterwarnings('ignore', 'no.*w', UserWarning)
    for k in 'now', 'nxt', 'nxt', 'NOOW': warnings.warn(k)
    warnings.warn('nxt', RuntimeWarning)
    print([(str(x.message), x.category) for x in w]); print(str(w[0])[:60])
for bad in (lambda: warnings.warn('x', int), lambda: warnings.simplefilter('nope'), lambda: warnings.filterwarnings('ignore', 3), lambda: warnings.warn('x', 'y')):
    try: bad()
    except (TypeError, ValueError) as e: print(type(e).__name__, e)
@warnings.deprecated('gone soon')
def f(a, b=2):
    "doc"
    return a + b
@warnings.deprecated('no class')
class K:
    def __init__(self, v): self.v = v
class Own(UserWarning): pass
with warnings.catch_warnings(record=True) as w:
    warnings.simplefilter('always')
    print(f(1), f(1, b=5), f.__name__, f.__doc__, f.__deprecated__, K(4).v)
    class Sub(K): pass
    Sub(3)
    warnings.warn('mine', Own)
    print([(str(x.message), x.category.__name__, x.lineno) for x in w])
seen = []
warnings.showwarning = lambda message, category, filename, lineno, file=None, line=None: seen.append((str(message), category.__name__, lineno))
warnings.warn('shown'); print(seen)
print(warnings.formatwarning('m', UserWarning, 'f.py', 3), end='')
with warnings.catch_warnings(action='error'):
    try: warnings.warn('bang')
    except UserWarning as e: print('raised', repr(e))
warnings.resetwarnings(); print(warnings.filters)
from warnings import warn, catch_warnings
with catch_warnings(record=True) as log: warn('direct'); print(len(log), log[0].message.args)
