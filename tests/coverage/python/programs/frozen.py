# Covers: builtin.frozenset
print(sorted(frozenset([1, 2, 2]) | frozenset([3])))
values = frozenset([1, 2, 3, 3])
print(len(values), bool(values), sorted(values & frozenset([3, 4, 5])))
print(sorted(values.difference([1], [2])), values.issubset([1, 2, 3]), values.isdisjoint([7]))
