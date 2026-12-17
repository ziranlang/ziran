# Covers: Dict
# Semantic companion; native entry evidence must come from the real frozen
# aliases.py image and the actual generate/enter API, not this marker.
def increment(words, counts):
    for word in words:
        counts[word] = counts.get(word, 0) + 1
    return counts

words = ['a'] * 17000 + ['b', 'a', 'b', 'a', 'c'] * 7000
counts = {'a': 7, 'b': -3, 'c': 11}
view = counts.items()
saved = counts.get
assert increment(words, counts) is counts
assert list(view) == [('a', 31007), ('b', 13997), ('c', 7011)]
assert saved('a', 0) == 31007
counts['a'] = -19
assert saved('a', 0) == -19
del counts['b']
assert saved('b', -23) == -23
counts['b'] = 5
assert list(counts) == ['a', 'c', 'b']

# A non-string key can compare equal to an existing string. A plain-string
# shortcut must not skip its hash/equality or select the wrong storage slot.
events = []
class StringAlias:
    def __hash__(self):
        events.append('hash')
        return hash('a')
    def __eq__(self, other):
        events.append('equal')
        return other == 'a'
key = StringAlias()
counts = {'a': 7}
events.clear()
increment([key] * 2049, counts)
assert len(counts) == 1 and counts['a'] == 2056
assert events.count('hash') == 4098
assert events.count('equal') == 4098
assert next(iter(counts)) == 'a'

# Coercion has observable behavior after lookup and before assignment.
class Number:
    def __add__(self, other):
        events.append('add')
        return 43
counts = {'a': Number()}
events.clear()
increment(['a'], counts)
assert events == ['add'] and counts['a'] == 43

# Failed arithmetic cannot partially publish a dictionary update.
counts = {'a': 1, 'b': None}
try:
    increment(['a', 'b', 'a'], counts)
except TypeError:
    pass
else:
    raise AssertionError('expected arithmetic failure')
assert counts == {'a': 2, 'b': None}

# Hash errors happen for get before the corresponding assignment or coercion.
class BadHash:
    def __hash__(self):
        events.append('bad-hash')
        raise ValueError('hash failure')
events.clear()
counts = {'a': 9}
try:
    increment([BadHash()], counts)
except ValueError as error:
    assert str(error) == 'hash failure'
else:
    raise AssertionError('expected hash failure')
assert events == ['bad-hash'] and counts == {'a': 9}
print('dictionary-semantics PASS')
