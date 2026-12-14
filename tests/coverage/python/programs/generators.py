# Covers: Yield YieldFrom
def steps(n):
    yield -1
    yield from range(n)
    yield n
s = steps(3)
print(next(s), list(s))
