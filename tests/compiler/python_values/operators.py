from collections import Counter, OrderedDict, deque

# Every operator on every pair of types gives CPython's value or CPython's error. Sets
# and counters are shown in sorted order, since their own order is not defined.
w = 2.0
other = 1.0 + 1.0


class Bits:
    def __and__(self, right):
        return "and"

    def __ror__(self, left):
        return "ror"

    def __rsub__(self, left):
        return "rsub"

    def __rlshift__(self, left):
        return "rlshift"


def plain(value):
    if isinstance(value, frozenset):
        return "frozenset " + plain(set(value))
    if isinstance(value, set):
        return "{" + ", ".join(sorted([repr(item) for item in value])) + "}"
    if hasattr(value, "most_common"):
        return "Counter " + repr(sorted(value.items()))
    return repr(value)


def show(name, value):
    try:
        text = plain(value())
    except Exception as error:
        text = type(error).__name__ + ": " + str(error)
    print(name, "=>", text)


a = Counter("aabbbc")
b = Counter("abbd")
c = Counter({"x": 2, "y": -1})
values = {
    "int": 3, "float": w, "none": None, "str": "ab", "list": [1, 2], "tuple": (1, 2),
    "dict": {1: 2}, "set": {1, w}, "frozenset": frozenset([2, 3]),
    "keys": {1: 2, 5: 6}.keys(),
}
operators = {
    "+": lambda x, y: x + y, "-": lambda x, y: x - y, "&": lambda x, y: x & y,
    "|": lambda x, y: x | y, "^": lambda x, y: x ^ y,
}


def pairs():
    for left in values:
        for right in values:
            for sign in operators:
                show(left + " " + sign + " " + right,
                     lambda: operators[sign](values[left], values[right]))


def inplace(sign, start, change):
    value = start
    if sign == "|":
        value |= change
    elif sign == "&":
        value &= change
    elif sign == "-":
        value -= change
    elif sign == "^":
        value ^= change
    else:
        value += change
    return plain(value) + (" same" if value is start else " new")


def item():
    box = {"a": {1, 2, 3}}
    box["a"] -= {other}
    return box["a"]


pairs()
show("|= set", lambda: inplace("|", {1, w, 3}, {other, 4}))
show("|= frozenset right", lambda: inplace("|", {1, w}, frozenset([2, 5])))
show("|= frozenset left", lambda: inplace("|", frozenset([1, 2]), {2, 5}))
show("|= empty", lambda: inplace("|", {1}, set()))
show("|= list", lambda: inplace("|", {1}, [1]))
show("|= keys", lambda: inplace("|", {1, 7}, {1: 2}.keys()))
show("|= int", lambda: inplace("|", 6, 3))
show("&= set", lambda: inplace("&", {1, w, 3}, {other, 4}))
show("&= frozenset right", lambda: inplace("&", {1, w}, frozenset([2, 5])))
show("&= frozenset left", lambda: inplace("&", frozenset([1, 2]), {2, 5}))
show("&= empty", lambda: inplace("&", {1}, set()))
show("&= list", lambda: inplace("&", {1}, [1]))
show("&= keys", lambda: inplace("&", {1, 7}, {1: 2}.keys()))
show("&= int", lambda: inplace("&", 6, 3))
show("-= set", lambda: inplace("-", {1, w, 3}, {other, 4}))
show("-= frozenset right", lambda: inplace("-", {1, w}, frozenset([2, 5])))
show("-= frozenset left", lambda: inplace("-", frozenset([1, 2]), {2, 5}))
show("-= empty", lambda: inplace("-", {1}, set()))
show("-= list", lambda: inplace("-", {1}, [1]))
show("-= keys", lambda: inplace("-", {1, 7}, {1: 2}.keys()))
show("-= int", lambda: inplace("-", 6, 3))
show("^= set", lambda: inplace("^", {1, w, 3}, {other, 4}))
show("^= frozenset right", lambda: inplace("^", {1, w}, frozenset([2, 5])))
show("^= frozenset left", lambda: inplace("^", frozenset([1, 2]), {2, 5}))
show("^= empty", lambda: inplace("^", {1}, set()))
show("^= list", lambda: inplace("^", {1}, [1]))
show("^= keys", lambda: inplace("^", {1, 7}, {1: 2}.keys()))
show("^= int", lambda: inplace("^", 6, 3))
show("+= counter", lambda: inplace("+", Counter("aabbbc"), b))
show("-= counter", lambda: inplace("-", Counter("aabbbc"), b))
show("|= counter", lambda: inplace("|", Counter("aabbbc"), b))
show("&= counter", lambda: inplace("&", Counter("aabbbc"), b))
show("item -=", item)
show('{w, 1} | {other}', lambda: {w, 1} | {other})
show('{w, (1, w)} & {(1, other)}', lambda: {w, (1, w)} & {(1, other)})
show('{1, 2, 3} - {2} - {3}', lambda: {1, 2, 3} - {2} - {3})
show('{1} | {2} | {3}', lambda: {1} | {2} | {3})
show('{1, 2} & {2.0}', lambda: {1, 2} & {2.0})
show('{2.0} & {1, 2}', lambda: {2.0} & {1, 2})
show('{1, 2} == {2, 1} | {1}', lambda: {1, 2} == {2, 1} | {1})
show('len({1, 2} ^ {2, 3})', lambda: len({1, 2} ^ {2, 3}))
show('{True} & {1}', lambda: {True} & {1})
show('{1} | Bits()', lambda: {1} | Bits())
show('{1} - Bits()', lambda: {1} - Bits())
show('Bits() & 1', lambda: Bits() & 1)
show('1 << Bits()', lambda: 1 << Bits())
show('a + b', lambda: a + b)
show('a - b', lambda: a - b)
show('b - a', lambda: b - a)
show('a | b', lambda: a | b)
show('a & b', lambda: a & b)
show('c + Counter()', lambda: c + Counter())
show('c - Counter()', lambda: c - Counter())
show('Counter() - c', lambda: Counter() - c)
show('+c', lambda: +c)
show('-c', lambda: -c)
show('c + c', lambda: c + c)
show('Counter({w: 1}) + Counter({other: 1})', lambda: Counter({w: 1}) + Counter({other: 1}))
show("a == Counter('cbbbaa')", lambda: a == Counter('cbbbaa'))
show('a == b', lambda: a == b)
show('a != b', lambda: a != b)
show('Counter(a=0) == Counter()', lambda: Counter(a=0) == Counter())
show("Counter(a=1) == {'a': 1}", lambda: Counter(a=1) == {'a': 1})
show("{'a': 1} == Counter(a=1)", lambda: {'a': 1} == Counter(a=1))
show('a == 3', lambda: a == 3)
show('a == None', lambda: a == None)
show("a in deque([Counter('aabbbc')])", lambda: a in deque([Counter('aabbbc')]))
show('OrderedDict([(1, 2), (3, 4)]) == OrderedDict([(3, 4), (1, 2)])', lambda: OrderedDict([(1, 2), (3, 4)]) == OrderedDict([(3, 4), (1, 2)]))
show('OrderedDict([(1, 2), (3, 4)]) == {3: 4, 1: 2}', lambda: OrderedDict([(1, 2), (3, 4)]) == {3: 4, 1: 2})
show('OrderedDict([(1, 2)]) == OrderedDict([(1.0, 2.0)])', lambda: OrderedDict([(1, 2)]) == OrderedDict([(1.0, 2.0)]))
show('a + 1', lambda: a + 1)
show("a - {'a': 1}", lambda: a - {'a': 1})
show('a & None', lambda: a & None)
show('sum([a, b], Counter())', lambda: sum([a, b], Counter()))
