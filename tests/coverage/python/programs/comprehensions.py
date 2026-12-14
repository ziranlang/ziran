# Covers: ListComp SetComp DictComp GeneratorExp
nums = range(6)
print([x*y for x in nums if x%2 for y in range(1, 3)])
print(sorted({x % 3 for x in nums}), {x: x*x for x in nums if x < 3})
print(sum(x*x for x in nums if x > 1))
