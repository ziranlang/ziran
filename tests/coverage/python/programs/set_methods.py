# Covers: builtin.frozenset.copy builtin.frozenset.difference builtin.frozenset.intersection builtin.frozenset.isdisjoint builtin.frozenset.issubset builtin.frozenset.issuperset builtin.frozenset.symmetric_difference builtin.frozenset.union builtin.set.add builtin.set.clear builtin.set.copy builtin.set.difference builtin.set.difference_update builtin.set.discard builtin.set.intersection builtin.set.intersection_update builtin.set.isdisjoint builtin.set.issubset builtin.set.issuperset builtin.set.pop builtin.set.remove builtin.set.symmetric_difference builtin.set.symmetric_difference_update builtin.set.union builtin.set.update
"""Compare set operations using deterministic output even for unordered results."""
s = {1, 2, 3}
t = {3, 4}
original = set.copy(s)
print(sorted(set.union(s, t)), sorted(set.intersection(s, t)))
print(sorted(set.difference(s, t)), sorted(set.symmetric_difference(s, t)))
print(set.isdisjoint(s, t), set.issubset(s, t), set.issuperset(s, [2]))
set.add(s, 5)
set.discard(s, 42)
set.remove(s, 1)
print(sorted(s))
set.update(s, t, [7])
print(sorted(s))
set.difference_update(s, [7, 4])
set.symmetric_difference_update(s, [3, 6])
print(sorted(s))
set.intersection_update(s, [2, 4])
print(set.pop(s), len(s))
set.clear(original)
print(len(original))
f = frozenset((1, 2, 3))
print(frozenset.copy(f) is f)
print(sorted(frozenset.union(f, t)), sorted(frozenset.intersection(f, t)))
print(sorted(frozenset.difference(f, t)), sorted(frozenset.symmetric_difference(f, t)))
print(frozenset.isdisjoint(f, t), frozenset.issubset(f, t), frozenset.issuperset(f, [2]))
for method, value in ((frozenset.copy, t), (set.copy, f)):
    try:
        print(method(value))
    except TypeError as error:
        print(error)
