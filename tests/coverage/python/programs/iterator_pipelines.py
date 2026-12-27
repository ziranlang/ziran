# Covers: stdlib.itertools.chain.from_iterable
# Calls: stdlib.itertools.accumulate stdlib.itertools.batched stdlib.itertools.compress stdlib.itertools.cycle stdlib.itertools.dropwhile stdlib.itertools.filterfalse stdlib.itertools.pairwise stdlib.itertools.starmap stdlib.itertools.takewhile stdlib.itertools.zip_longest
import itertools as it

print(list(it.chain.from_iterable([[], [1], (2, 3), [], range(4, 6)])))
print(list(it.accumulate([2, 3, 4], lambda x, y: x * y, initial=5)))
print(list(it.accumulate([], initial=0)))
print(list(it.batched(range(5), 2)))
try:
    print(list(it.batched('abcde', 2, strict=True)))
except ValueError as error:
    print(str(error))
print(list(it.compress('abcdef', [True, 0, 1, 0, 2])))
cycle = it.cycle([1, 4, 2])
print(list(it.islice(cycle, 7)))
values = [1, 2, 4, 2, 5]
print(list(it.dropwhile(lambda x: x < 4, values)))
print(list(it.takewhile(lambda x: x < 4, values)))
print(list(it.filterfalse(lambda x: x < 4, values)))
print(list(it.pairwise(values)), list(it.pairwise([0])))
print(list(it.starmap(pow, [(2, 3), (3, 2), (5, 0)])))
print(list(it.zip_longest('ab', [1, 2, 3], [], fillvalue='?')))
