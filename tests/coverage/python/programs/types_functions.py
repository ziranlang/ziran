# Covers: stdlib.types stdlib.types.BuiltinFunctionType stdlib.types.FunctionType stdlib.types.GeneratorType stdlib.types.LambdaType
# Calls: stdlib.types.GenericAlias stdlib.types.MappingProxyType stdlib.types.MethodType stdlib.types.ModuleType stdlib.types.SimpleNamespace stdlib.types.new_class
import math
def f(): pass
class A:
    def m(self): pass
    @classmethod
    def c(cls): pass
    @staticmethod
    def s(): pass
a = A()
def g(): yield 1
async def co(): pass
def show(n, x):
    try: print(n, type(x), type(x).__name__)
    except Exception as e: print(n, e)
show('f', f); show('lambda', lambda: 1); show('m', a.m); show('c', A.c); show('s', A.s); show('A.m', A.m)
show('len', len); show('floor', math.floor); show('append', [].append); show('g', g()); show('mod', math); show('type', A); show('int', int)
print(a.m.__self__ is a, a.m.__func__ is A.m, A.m.__qualname__, f.__qualname__, a.m.__name__, f.__module__, A.__module__, a.__module__, a.m.__module__)
print(callable(len), isinstance(len, type(len)), isinstance(f, type(f)), isinstance(len, type(f)), isinstance(a.m, type(f)))
import types, math, json, collections
def f(a): return a
class A:
    v = 3
    def m(self): return self.v
def g(): yield
a = A()
print(isinstance(f, types.FunctionType), isinstance(lambda: 0, types.LambdaType), types.LambdaType is types.FunctionType, isinstance(a.m, types.MethodType), isinstance(a.m, types.FunctionType), isinstance(len, types.BuiltinFunctionType), isinstance(g(), types.GeneratorType))
b = types.MethodType(f, 5); print(b(), b.__self__, b.__func__ is f, type(b))
m = types.ModuleType('mine'); m.x = 3; print(m.x, m.__name__, m, isinstance(m, types.ModuleType), isinstance(math, types.ModuleType), isinstance(json, types.ModuleType), type(collections))
B = types.new_class('B', (A,), {}, lambda ns: ns.update(w=4)); print(B().w, B().m(), B.__name__, B.__mro__)
print(types.NoneType, types.EllipsisType, types.NotImplementedType, types.SimpleNamespace(a=1), type(types.MappingProxyType({})), types.UnionType, types.GenericAlias(list, (int,)))
from types import FunctionType, SimpleNamespace as NS
print(NS(q=2).q, FunctionType)
print(len, print, min, math.floor, min.__name__, type(min), type(max))
class R:
    def __repr__(self): return 'R!'
    def go(self): pass
    @classmethod
    def cm(cls): pass
print(R().go, R.cm, [R().go])
try: f.nothere
except AttributeError as e: print(e)
