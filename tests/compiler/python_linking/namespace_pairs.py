from types import SimpleNamespace
def f(cls): return cls([("k",[1,2.5,None])])
print(f(SimpleNamespace).k)
