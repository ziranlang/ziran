"""Functions can have any name, also one that means something in JavaScript."""


def Array(x):
    return [len(x), str(x)] if x else Array("é😀")


def String(x):
    return f"{x!r:>6}" + str(len([x]))


def Map(x):
    return {y: y for y in x}


def new(typeof, var=2):
    def this(delete):
        return delete + typeof * var
    return this


def arguments(*undefined, **void):
    return undefined, void


async def let(x):
    return x


def eval(x):
    yield from (x, arguments(x, a=x))


print(Array(""), String("a"), Map("ab"), new(2)(3), arguments(1, b=2), list(eval(4)))
