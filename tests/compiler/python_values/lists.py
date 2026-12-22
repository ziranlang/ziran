# Changing a list in place reaches everyone who holds it.
def show(name, f):
    try: r = repr(f())
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, "=>", r)
def add(v, w):
    keep = v
    v += w
    return (keep, v is keep)
def mul(v, w):
    keep = v
    v *= w
    return (keep, v is keep)
show("list", lambda: add([1], [2]))
show("list tuple", lambda: add([1], (2, 3)))
show("list str", lambda: add([1], "ab"))
show("list range", lambda: add([1], range(2)))
show("list int", lambda: add([1], 2))
show("list self", lambda: (lambda v: add(v, v))([1, 2]))
show("tuple", lambda: add((1,), (2,)))
show("str", lambda: add("a", "b"))
show("mul", lambda: mul([1, 2], 2))
show("mul 0", lambda: mul([1, 2], 0))
show("mul t", lambda: mul((1, 2), 2))
show("mul true", lambda: mul([1, 2], True))
show("mul f", lambda: mul([1, 2], 2.0))
show("bool", lambda: False * -1)
show("bool2", lambda: 0 * -1)
