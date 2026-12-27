# Covers: FunctionDef builtin.property stdlib.contextlib.contextmanager
class A:
    "cls"
    def m(self):
        "doc m"
    def n(self): pass
    @property
    def p(self):
        "pp"
        return 1
def f():
    """long
    text"""
print(A().m.__doc__, A.m.__doc__, A().n.__doc__, f.__doc__, A.__doc__, A().__doc__, A.p.__doc__, getattr(A(), "m").__doc__, (lambda: 1).__doc__)
f.x=1
print(f.x, f.__dict__)
class D:
    """First line.

      indented more
    back \\n here
      """
    def m(self):
        '''   spaces "q"
        two'''
print(repr(D.__doc__), repr(D.m.__doc__))
import contextlib
class K:
    @contextlib.contextmanager
    def cm(self, a):
        "cm doc"
        yield a * 2
with K().cm(3) as v: print(v)
try:
    try: 1//0
    except ZeroDivisionError as e: raise KeyError('k') from e
except KeyError as x:
    x.add_note('n'); print(x.__notes__)
    y = x.with_traceback(None); print(y is x, y.__traceback__)
class E(Exception): pass
e = E(1); print(e.__cause__, e.__context__, e.__suppress_context__, e.__traceback__, e.__module__, type(e).__qualname__)
