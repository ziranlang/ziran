# Covers: Dict
events = []
class BoolHash:
    def __hash__(self): return True
    def __eq__(self, other):
        events.append('equal')
        return isinstance(other, BoolHash)

d = {}
d[BoolHash()] = None
print('bool-hash', d[BoolHash()], len(d), events)
d = {True: 'bool', 1: 'int', 1.0: 'float'}
print('numeric', len(d), d[True], d[1], next(iter(d)) is True)
d = {9007199254740992: 'integer', 9007199254740992.0: 'float'}
print('wide', len(d), d[9007199254740992], d[9007199254740992.0])
d = {-9007199254740992: 'integer', -9007199254740992.0: 'float'}
print('negative-wide', len(d), list(d.values()))
class Negative:
    def __init__(self, name, code): self.name, self.code = name, code
    def __hash__(self):
        events.append('hash:' + self.name)
        return self.code
    def __eq__(self, other):
        events.append('eq:' + self.name + ':' + other.name)
        return self.name == other.name
for code in [-1, -2, -9223372036854775808, 9223372036854775807, 10**100]:
    events.clear()
    key = Negative('stored', code)
    d = {key: 7}
    print(d[Negative('stored', code)], next(iter(d)) is key, events)
# Equal-size mutation during collision comparison must preserve cached hash
# and the retained key, even when a different entry disappears.
d = {}
changed = False
class Mutator:
    def __init__(self, name): self.name = name
    def __hash__(self): return 7
    def __eq__(self, other):
        global changed
        if not changed:
            changed = True
            del d['unrelated']
            d['replacement'] = None
        return self.name == other.name
stored = Mutator('stored')
d[stored] = 19
d['unrelated'] = None
print(d[Mutator('stored')], next(iter(d)) is stored, list(d.values()))
