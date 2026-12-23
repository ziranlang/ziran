# Covers: Attribute builtin.hasattr builtin.getattr builtin.delattr builtin.isinstance
class A:
    x = 1
    def m(self): return 2
def f(): return 1
a = A()
f.tag = 5
def show(what, call):
    try:
        print(what, "->", call())
    except Exception as e:
        print(what, "->", type(e).__name__, e)
show("a.y", lambda: a.y)
show("A.y", lambda: A.y)
show("f.y", lambda: f.y)
show("f.tag", lambda: f.tag)
show("a.m.y", lambda: a.m.y)
show("hasattr", lambda: [hasattr(a, "y"), hasattr(A, "y"), hasattr(f, "y"), hasattr(f, "tag"), hasattr(a, "m"), hasattr(len, "y")])
show("getattr", lambda: [getattr(a, "y", 7), getattr(A, "y", 7), getattr(f, "y", 7), getattr(f, "tag", 7)])
show("getattr none", lambda: getattr(f, "y"))
show("getattr class", lambda: getattr(A, "y"))
show("str", lambda: "s".nope)
show("int", lambda: (1).nope)
show("list", lambda: [].nope)
show("none", lambda: None.nope)
show("repr", lambda: (A.m.__qualname__, f.__qualname__))
show("isinstance", lambda: [isinstance(f, type), isinstance(A, type), isinstance(int, type), isinstance(len, type), callable(f)])
l = len
show("len", lambda: (l.__name__, l("abc"), f.__name__))
def outer():
    class Local:
        def m(self): pass
    return Local.__qualname__, Local.m.__qualname__
show("local", outer)
show("del", lambda: delattr(a, "nope"))
def d():
    del f.tag
    return hasattr(f, "tag")
show("del f.tag", d)
import math
show("module", lambda: math.nope)
