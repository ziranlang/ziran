# Without a word of JavaScript in the program, nothing has JavaScript's names.
class Named:
    def __init__(self, name):
        self.name = name


named = Named("py")
for name in ("constructor", "toString", "valueOf", "__proto__", "hasOwnProperty"):
    print(name, hasattr(named, name), name in {"a": 1}, hasattr([1], name), hasattr("s", name), hasattr(print, name))
