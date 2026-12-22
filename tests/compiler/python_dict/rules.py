"""Dictionary rules that a copy kept beside the Map must not break."""


class Key:
    def __init__(self, name, hook=None):
        self.name = name
        self.hook = hook

    def __hash__(self):
        return hash(self.name)

    def __eq__(self, other):
        if self.hook is not None:
            self.hook()
        return self.name == (other.name if isinstance(other, Key) else other)


def outcome(work):
    try:
        return work()
    except (KeyError, RuntimeError, TypeError) as error:
        return type(error).__name__ + ": " + str(error)


d = {1: "int"}
d[1.0] = "float"
d[True] = "bool"
print(d, d[1], d[1.0], d[True], len(d))
d = {1.0: "float"}
d[1] = "int"
print(d, d[True], 1 in d, 1.0 in d, True in d)
d = {True: "bool"}
d[1] = "one"
print(d, d[1.0], d.get(1), d.get(2), d.get(2, "none"))
d = {0: "zero"}
d[-0.0] = "minus"
print(d, d[0], d[False], d[0.0])
d = {-0.0: "minus"}
d[0] = "zero"
print(d, d[-0.0])
nan = float("nan")
d = {float("nan"): 1}
print(float("nan") in d, d.get(float("nan"), "none"), len(d))
big = 2 ** 70
d = {big: "big", 2 ** 53: "edge", 2 ** 53 + 1: "above"}
print(d[2 ** 70], d[2 ** 53], d[2 ** 53 + 1], 2 ** 70 + 1 in d, float(2 ** 70) in d)
d = {(1, 2): "pair", "a": None, "": 0}
print(d[(1, 2)], d[(1.0, True + 1)], d["a"], d[""], "a" in d, d.get("a", 5), "b" in d)
d = {"one": 1}
d[Key("one")] = 2
print(d["one"], len(d), Key("one") in d, d[Key("one")])
d = {Key("two"): 2}
d["two"] = 3
print(d["two"], len(d), "two" in d, d.get("two"))
print(outcome(lambda: d["missing"]), outcome(lambda: d[4]), outcome(lambda: d[[1]])[:9])

d = {str(i): i for i in range(20)}
del d["3"], d["7"]
d["3"] = 33
d["5"] = 55
print(list(d), list(d.values())[-1], d.pop("5"), d.popitem(), len(d))
keys, items, values = d.keys(), d.items(), d.values()
d["new"] = 1
d["new"] += 1
del d["0"]
print(list(keys)[-2:], list(items)[-1], list(values)[-1], "0" in keys, len(items))


def shrink():
    for key in d:
        del d[key]


def grow():
    for key in d:
        d[key + "x"] = 0


def change():
    for key in d:
        d[key] = -1
    return sorted(set(d.values()))


print(outcome(shrink), len(d))
print(outcome(grow), len(d))
print(change())
copy = d.copy()
copy["only"] = 1
d["two"] = 2
print("only" in d, "two" in copy, len(copy) - len(d))
copy.clear()
print(copy, "only" in copy, copy.get("only", 0))
copy["again"] = 1
print(copy, d == dict(d), d.setdefault("two", 9), d.setdefault("three", 3))

nest = {"a": {"b": {"c": 1}}}
nest["a"]["b"]["c"] += 1
nest["a"]["x"] = nest["a"]["b"]
nest["a"]["x"]["d"] = 5
print(nest, nest["a"]["b"]["d"])

# A comparison that writes the dictionary while it is being written.
d = {}
noisy = Key("k", lambda: d.__setitem__("during", len(d)))
d[noisy] = 1
d[Key("k")] = 2
print(sorted(str(k) for k in d if isinstance(k, str)), d["during"], "during" in d, d[Key("k")], len(d))

s = {1, 2.0, True, "a"}
s.add(1.0)
s.add(2)
s.discard("a")
s.add("b")
print(len(s), 1.0 in s, 2 in s, "a" in s, "b" in s, sorted(x for x in s if x != "b"))
s.clear()
print(len(s), 1 in s)
