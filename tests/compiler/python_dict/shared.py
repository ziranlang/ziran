"""Python and TypeScript write the same dictionary in turn."""
import other

d = {"a": 1, "b": 2}
other.put(d, "a", 10)
print(d["a"], list(d.items()), d == {"a": 10, "b": 2})
other.put(d, "c", 3)
print("c" in d, len(d), list(d), "x" in d)
other.drop(d, "b")
print("b" in d, d.get("b", "none"), list(d), len(d))
d["b"] = 5
other.put(d, "b", 6)
d["b"] += 1
print(d["b"], list(d.items()))
other.put(d, 1, "one")
print(d[1.0], d[True], 1.0 in d)
d[1.0] = "changed"
print(d[1], len(d))
other.wipe(d)
print(d, len(d), "a" in d)

words = ["w" + str(i % 7) for i in range(3000)]
seen = {w: 0 for w in words}
for turn in range(4):
    other.count(seen, words)
    seen["w0"] += 1
    print(sorted(seen.items())[:3], sum(seen.values()))
sums = {"total": 0, 1.5: "x"}
for turn in range(3):
    other.total(sums, 5000)
    print(sums["total"], list(sums.values()), sums.pop(1.5, "gone"))
numbers = {0: 7}
other.fill(numbers, 5000)
print(numbers[0], numbers[4999.0], len(numbers), sum(numbers.values()))


def walk():
    for key in d:
        other.put(d, str(key) + "!", 0)


d["k"] = 1
try:
    walk()
except RuntimeError as error:
    print(error)
