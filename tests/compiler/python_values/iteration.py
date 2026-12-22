# Values that are no containers raise an error instead of being empty.
def show(name, f):
    try: r = repr(f())
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, "=>", r)
w = 2.0
class A:
    pass
def loop(v):
    n = 0
    for x in v:
        n += 1
    return n
def unpack(v):
    a, b = v
    return a
show("list", lambda: list(w))
show("set", lambda: set(w))
show("tuple", lambda: tuple(w))
show("for", lambda: loop(w))
show("unpack", lambda: unpack(w))
show("len", lambda: len(w))
show("sum", lambda: sum(w))
show("in", lambda: 1 in w)
show("dict", lambda: dict(w))
show("iter", lambda: iter(w))
show("star", lambda: [*w])
show("int", lambda: list(2))
show("obj", lambda: list(A()))
show("sorted", lambda: sorted(w))
show("join", lambda: "".join(w))
show("extend", lambda: [1].extend(w))
show("max", lambda: max(w))
show("bool", lambda: [bool(w), bool(0.0), not 0.0])
show("while", lambda: "t" if 0.0 else "f")
show("zip", lambda: list(zip(w)))
show("and", lambda: 0.0 or 5)
show("map", lambda: list(map(str, w)))
show("none", lambda: list(None))
show("fn", lambda: list(show))
show("len int", lambda: len(2))
show("len obj", lambda: len(A()))
show("len none", lambda: len(None))
show("type", lambda: list(A))
show("range", lambda: list(range(3)))
show("keys", lambda: list({1: 2}))
