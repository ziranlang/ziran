def show(name, f):
    try: r = repr(f())
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, "=>", r)
show("map", lambda: list(map(str.strip, [" a ", "b "])))
show("type call", lambda: str.upper("a"))
show("key", lambda: sorted(["b", "A", "c"], key=str.lower))
show("list", lambda: list.index([1, 2], 2))
show("wrong type", lambda: str.strip(5))
show("no argument", lambda: str.strip())
show("bound", lambda: "a,b".split(","))
show("getattr", lambda: [getattr("éa b", m)() for m in ("title", "upper", "swapcase", "split")])
show("getattr bytes", lambda: getattr(b"a b", "split")())
show("getattr number", lambda: getattr(5, "bit_length")())
show("getattr format", lambda: getattr("{}", "format")(3))
show("hasattr", lambda: [hasattr(x, n) for x in (5, 1.5, "a", b"a") for n in ("real", "numerator", "title", "tittle", "casefold", "hex")])
show("translate", lambda: "abc".translate(str.maketrans("ab", "xy", "c")))
show("maketrans dict", lambda: "abc".translate(str.maketrans({"a": None, "b": "zz", 99: 100})))
show("maketrans length", lambda: str.maketrans("ab", "x"))
show("bytes translate", lambda: b"abc".translate(bytes.maketrans(b"a", b"b"), b"c"))
show("bytearray", lambda: [bytearray(b" a ").strip(), str(bytearray(b"b"))])
class Own:
    title = "T"
    real = 3
    def count(self, x): return x * 2
    def format(self, a): return a
    def hex(self): return "h"
own = Own()
show("own names", lambda: (own.title, own.real, own.count(2), own.format(1), own.hex()))
