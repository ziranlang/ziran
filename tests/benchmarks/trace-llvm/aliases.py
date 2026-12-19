"""Repeated keys alias one map slot, including runs across batch boundaries."""
def count_into(words, counts):
    for word in words:
        counts[word] = counts.get(word, 0) + 1
    return counts

def count(words, a, b, c):
    counts = {}
    counts['a'] = a
    counts['b'] = b
    counts['c'] = c
    for word in words:
        counts[word] = counts.get(word, 0) + 1
    return counts

keys = ['a'] * 17000 + ['b', 'a', 'b', 'a', 'c'] * 7000
counts = count(keys, 7, -3, 11)
print(counts['a'], counts['b'], counts['c'])
# A second call reuses the trace against another map and numeric slots.
counts = count(keys, -101, 103, -107)
print(counts['a'], counts['b'], counts['c'])

# Parameter maps retain the same observable alias semantics.
counts = count_into(keys, {'a': 7, 'b': -3, 'c': 11})
print(counts['a'], counts['b'], counts['c'])

# The kernels compile asynchronously while the batches above run.
# Identical repeats after publication give the compiled entries their
# workload without sleeps, forced compilation or unrelated warm-ups,
# the same solution the replay case documents.
for repeat in range(16):
    counts = count(keys, 7, -3, 11)
    if repeat % 2:
        counts = count_into(keys, {'a': 7, 'b': -3, 'c': 11})
    print(counts['a'], counts['b'], counts['c'])
