# Covers: stdlib.traceback stdlib.types.TracebackType
import sys, traceback, types, io
def lines(tb): return [(s.name, s.lineno) for s in traceback.extract_tb(tb)]
def show(e, limit=None, chain=True):
    while e is not None:
        print(type(e).__name__, e, [(s.name, s.lineno) for s in traceback.extract_tb(e.__traceback__, limit)])
        e = (e.__cause__ or e.__context__) if chain else None
class M:
    def __enter__(self): return self
    def __exit__(self, t, v, tb): print('exit', tb.tb_lineno, tb.tb_next.tb_lineno if tb.tb_next else None)
def low(x): return 1 // x
def f(x):
    try:
        with M():
            low(x)
    except KeyError as k:
        print(k)
    except ZeroDivisionError as e:
        show(e)
        raise
    finally:
        print('done')
def g():
    try:
        f(0)
    except ZeroDivisionError as e:
        raise RuntimeError('r') from e
def h():
    try: g()
    except RuntimeError as e:
        show(e); show(e, limit=1); show(e, chain=False)
        raise e
try: h()
except RuntimeError as e: show(e, chain=False)
class P:
    @property
    def v(self): return self.w[3]
    w = [1]
    def __iter__(self):
        for i in range(3):
            if i == 1: raise LookupError('it')
            yield i
def gen():
    yield 1
    raise OSError(2, 'x')
for bad in (lambda: P().v, lambda: list(P()), lambda: [i for i in gen()], lambda: int('z'), lambda: None.foo, lambda: 1 + 'a', lambda: [1, 2].index(5), lambda: sorted([1, 'a']), lambda: list(1 / x for x in [0])):
    try: bad()
    except Exception as e: print(type(e).__name__, [(s.name, s.lineno) for s in traceback.extract_tb(e.__traceback__)])
e = ValueError('never raised'); print(e.__traceback__, traceback.format_exception(e))
def rec(n):
    if n: rec(n - 1)
    else: raise ValueError('deep')
try: rec(40)
except ValueError as e: show(e)
out = io.StringIO()
def inner(): print([(s.name, s.lineno) for s in traceback.extract_stack()][-2:], sys._getframe().f_code.co_name, sys._getframe(1).f_lineno, sys._getframe().f_code.co_firstlineno)
inner()
try: raise ValueError(1)
except ValueError as e:
    t = e.__traceback__; print(type(t).__name__, type(t.tb_frame).__name__, type(t.tb_frame.f_code).__name__, isinstance(t, types.TracebackType), e.with_traceback(None) is e, e.__traceback__)
    e2 = KeyError('w').with_traceback(t); print(e2.__traceback__ is t)

# A second error in the handler leaves the lines of the first alone.
def first(): raise ValueError('first')
def second(): raise KeyError('second')
try:
    try: first()
    except ValueError as e:
        kept = e
        try: second()
        except KeyError as inner_error: show(inner_error)
        show(kept)
        raise TypeError('third')
except TypeError as e:
    show(e); print(e.__context__ is kept)
def steps():
    try: yield 1
    except ValueError as e:
        print(e.__traceback__.tb_frame.f_code.co_name, e.__traceback__.tb_next)
        raise RuntimeError('from a generator') from e
s = steps(); next(s)
try: s.throw(ValueError('sent'))
except RuntimeError as e: show(e, chain=False)
def again(e): raise e
try: again(kept)
except ValueError as e: show(e)
def cleans():
    try: first()
    finally: print('finally')
try: cleans()
except ValueError as e: show(e)
stack = traceback.StackSummary.from_list([('a.py', 3, 'f', 'x = 1'), ('a.py', 9, 'g', '')])
print(''.join(stack.format()), stack[0], tuple(stack[0]), len(stack[0]))
print(''.join(traceback.format_list([('r.py', 1, 'r', '')] * 6)))
