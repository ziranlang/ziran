# Covers: Name Delete
import contextlib
def t(n, f, *a):
    try: print(n, f(*a))
    except Exception as e: print(n, type(e).__name__, e)
def a(c):
    if c: v = 1
    return v
t('if', a, 1); t('if', a, 0)
def b(n):
    for i in range(n): last = i
    return i, last
t('for', b, 2); t('for', b, 0)
def c(n):
    while n:
        n -= 1; w = n
        if n == 1: break
    else: w = 'else'
    return w
t('while', c, 3); t('while', c, 0)
def d(x):
    try: r = 10 // x
    except ZeroDivisionError as e: msg = str(e)
    return r
t('try', d, 5); t('try', d, 0)
def d2(x):
    try: 1 // x
    except ZeroDivisionError as e: pass
    return e
t('exc', d2, 0); t('exc', d2, 1)
def d3(x):
    try: q = 1 // x
    finally: z = 1
    return q, z
t('fin', d3, 1); t('fin', d3, 0)
def e():
    count += 1
t('aug', e)
def g():
    print(later); later = 1
t('early', g)
def h():
    def inner(): return z
    r = None
    try: r = inner()
    except NameError as e: r = str(e)
    z = 5
    return r, inner()
def k():
    z = 5
    def inner(): return z
    del z
    return inner()
t('freedel', k)
def m(v):
    match v:
        case 1: q = 'one'
        case [x, *y]: q = x
    return q
t('match', m, 1); t('match', m, [3]); t('match', m, 2)
def w():
    with contextlib.suppress(ValueError):
        raise ValueError
        s = 1
    return s
t('with', w)
def p(x):
    del x
    return x
t('param', p, 1)
def bo(x): return (x and (y := 5)), y
t('walrus', bo, 1); t('walrus', bo, 0)
def init():
    global state; state = 'on'
def use(): return state
t('glob', use); init(); t('glob', use)
def dl():
    global state; del state
dl(); t('globdel', use)
t('deldel', dl)
for q in []: pass
t('mod', lambda: q)
try: print(q)
except NameError as e: print(e)
if len('') > 1: input = 3
print(callable(input))
try: unicode
except NameError: unicode = str
print(unicode('x'))
class A:
    v = 1
    if v > 2: w2 = 1
    del v
print(hasattr(A, 'v'), hasattr(A, 'w2'))
def tw():
    while True:
        try: val = int('5')
        except ValueError: continue
        break
    return val
t('loop', tw)
def ret(x):
    if x: y = 1
    else: raise KeyError(x)
    return y
t('ret', ret, 1); t('ret', ret, 0)
x: int
try: x
except NameError as e: print(e)
def gen():
    if False: yv = 1
    yield yv
t('gen', lambda: list(gen()))
def lp():
    for i in range(3):
        if i: print(prev, end=' ')
        prev = i
        if i == 1: del prev; break
    return prev
t('lp', lp)
