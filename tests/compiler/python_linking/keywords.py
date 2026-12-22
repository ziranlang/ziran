from types import SimpleNamespace
n=SimpleNamespace(a=1)
print(getattr(n,"__dict__")["a"])
def g(**kw): return kw
print(g(a=1,b=[2]), len(g()), list(g(z=1)))
