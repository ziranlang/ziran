def show(name, f):
    try: r = repr(f())
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, "=>", r)
class A:
    x = 1
    def __init__(self): self.y = None
class G:
    def __getattr__(self, name):
        if name == "no": raise AttributeError("no " + name)
        return name.upper()
class P:
    @property
    def bad(self): raise AttributeError("inner")
    @property
    def ok(self): return 5
a = A()
def attempt(f):
    try:
        f()
        return "no error"
    except AttributeError:
        return "caught"
show("has", lambda: [hasattr(a, "x"), hasattr(a, "y"), hasattr(a, "z")])
show("has builtin", lambda: [hasattr([], "append"), hasattr([], "foo"), hasattr("", "upper"), hasattr("", "foo"), hasattr(2, "foo"), hasattr({}, "keys"), hasattr({}, "foo"), hasattr(2.0, "foo"), hasattr(None, "foo")])
show("has builtin 2", lambda: [hasattr([], "index"), hasattr([], "remove"), hasattr({1}, "union"), hasattr(2.0, "is_integer"), hasattr((1,), "index")])
show("has class", lambda: [hasattr(A, "x"), hasattr(A, "y")])
show("has getattr", lambda: [hasattr(G(), "q"), hasattr(G(), "no")])
show("has property", lambda: [hasattr(P(), "bad"), hasattr(P(), "ok")])
show("get", lambda: getattr(a, "x"))
show("get none", lambda: getattr(a, "y", 3))
show("get default", lambda: getattr(a, "z", 3))
show("get default none", lambda: getattr(a, "z", None))
show("get missing", lambda: getattr(a, "z"))
show("get missing list", lambda: getattr([], "z"))
show("get missing int", lambda: getattr(2, "z"))
show("get missing class", lambda: getattr(A, "z"))
show("getattr", lambda: G().hello)
show("getattr no", lambda: G().no)
show("getattr default", lambda: getattr(G(), "no", 4))
show("property", lambda: P().bad)
show("property default", lambda: getattr(P(), "bad", 6))
show("try", lambda: attempt(lambda: a.z))
show("try call", lambda: attempt(lambda: a.z()))
show("try list", lambda: attempt(lambda: [].foo()))
show("try nested", lambda: attempt(lambda: a.z.q))
show("try none", lambda: attempt(lambda: a.y.q))
show("print", lambda: a.z)
