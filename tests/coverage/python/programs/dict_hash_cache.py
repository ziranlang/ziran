# Covers: Dict
events = []

def make():
    return {}

class Key:
    def __init__(self, name, code=7):
        self.name = name
        self.code = code
    def __hash__(self):
        events.append('hash:' + self.name)
        return self.code
    def __eq__(self, other):
        events.append('eq:' + self.name + ':' + other.name)
        return self.name == other.name

d = make()
a = Key('a')
b = Key('b')
d[a] = None
print(events); events.clear()
print(d[a], events); events.clear()
print(d.get(Key('a'), 'missing'), Key('a') in d, len(d))
print(events); events.clear()
d[Key('a')] = 17
print(len(d), next(iter(d)) is a, d[a], events); events.clear()
d[b] = 23
print(events); events.clear()
# A stored hash must not be recomputed, even if the callback now returns another
# value. Query with a distinct key carrying the original insertion hash.
a.code = 999
print(d[Key('a')], events); events.clear()
a.code = 7
print(d.setdefault(Key('a'), 99), events); events.clear()
print(d.setdefault(Key('c'), 31), len(d), events); events.clear()
copy = d.copy()
print(len(copy), events, list(copy.values())); events.clear()
print(d.pop(Key('a')), len(d), events); events.clear()
print(d.get(Key('a'), 'missing'), events); events.clear()
del d[Key('b')]
print(len(d), events); events.clear()
print(d.popitem()[1], len(d), events); events.clear()
print(d.pop('absent', None), 'absent' in d)
try:
    d['absent']
except KeyError:
    print('KeyError')
for key in [[], ([],), {}]:
    try:
        d[key] = 7
    except TypeError:
        print('unhashable', len(d))
d[('tuple', (1, 2))] = None
print(('tuple', (1, 2)) in d, d[('tuple', (1, 2))], list(d.items()))
print(list(reversed(d)))
view = d.keys()
d['later'] = 7
print(len(view), list(view), 'later' in view)
iterator = iter(d)
print(next(iterator))
d['mutation'] = 9
try:
    next(iterator)
except RuntimeError as exc:
    print(type(exc).__name__, str(exc))
d.clear()
d['self'] = d
print(repr(d))

class BadHash:
    def __hash__(self):
        raise ValueError('hash failed')
try:
    d[BadHash()] = 7
except ValueError as exc:
    print(str(exc), len(d))

class EqKey:
    def __init__(self, name): self.name = name
    def __hash__(self): return 11
    def __eq__(self, other):
        raise ValueError('equality failed')
d = make()
d[EqKey('stored')] = 1
try:
    d[EqKey('query')]
except ValueError as exc:
    print(str(exc), len(d))

# A callback can delete the entry being compared. The search must restart with
# the already computed query hash, rather than return a dead value.
d = make()
mutated = False
class Mutating:
    def __init__(self, name): self.name = name
    def __hash__(self):
        events.append('hash:' + self.name)
        return 13
    def __eq__(self, other):
        global mutated
        events.append('eq:' + self.name)
        if not mutated:
            mutated = True
            d.clear()
        return True
stored = Mutating('stored')
d[stored] = 5
events.clear()
print(d.get(Mutating('query'), 'gone'), len(d), events)

# Rich comparison dispatch and truth conversion belong to the adapter.
events.clear()
class Left:
    def __hash__(self): return 19
    def __eq__(self, other):
        events.append('left')
        return NotImplemented
class Right:
    def __hash__(self): return 19
    def __eq__(self, other):
        events.append('right')
        return True
d = make()
d[Left()] = 42
print(d[Right()], events); events.clear()
class Sub(Left):
    __hash__ = Left.__hash__
    def __eq__(self, other):
        events.append('sub')
        return True
try:
    print(d[Sub()], events)
except TypeError as exc:
    print('subclass hash failure:', type(exc).__name__)
events.clear()
class Verdict:
    def __bool__(self):
        events.append('truth')
        return True
class Rich:
    def __hash__(self): return 23
    def __eq__(self, other):
        events.append('rich')
        return Verdict()
d = make()
d[Rich()] = None
print(Rich() in d, events); events.clear()

d = make()
a = Key('tuple-element')
d[(a, 1)] = 31
events.clear()
print(d[(a, 1)], events); events.clear()
print(d[(Key('tuple-element'), 1)], events); events.clear()

# Equality can append a matching collider during a lookup.
d = make()
inserted = False
class Inserting:
    def __init__(self, name): self.name = name
    def __hash__(self):
        events.append('hash:' + self.name)
        return 29
    def __eq__(self, other):
        global inserted
        events.append('eq:' + self.name + ':' + other.name)
        if self.name == 'first' and not inserted:
            inserted = True
            d[Inserting('target')] = 37
        return self.name == other.name
d[Inserting('first')] = 0
events.clear()
print(d[Inserting('target')], events); events.clear()

d = make()
for key in ['a', 'b', 'c']: d[key] = key
it = iter(d)
print(next(it))
del d['a']
d['d'] = 'd'
print(next(it), next(it))
try:
    next(it)
except RuntimeError as exc:
    print(str(exc))

# Compaction must preserve a live iterator position after equal-size changes.
d = make()
for key in range(200): d[key] = key
it = iter(d)
print(next(it))
for key in range(1, 151): del d[key]
for key in range(200, 350): d[key] = key
print(next(it), next(it), len(d))

# Probe callbacks are observable, including repeated collision probes.
events.clear()
class Collision:
    def __init__(self, number): self.number = number
    def __hash__(self):
        events.append('h' + str(self.number))
        return 42
    def __eq__(self, other):
        events.append('e' + str(self.number) + ':' + str(other.number))
        return self.number == other.number

d = make()
for number in range(10):
    d[Collision(number)] = number
    print(number, events)
    events.clear()
print(d[Collision(8)], events); events.clear()
del d[Collision(3)]
print(events); events.clear()
d[Collision(11)] = 11
print(events); events.clear()

# Copy/update use insertion hashes, without invoking stored-key __hash__.
source = make()
a = Key('source')
source[a] = 4
events.clear()
a.code = 997
d = make()
view = d.keys()
d.update(source)
print(len(view), next(iter(view)) is a, list(d.values()), events)
events.clear()
a.code = 7
print(d[Key('source')], events); events.clear()
d.update([('left', 1), ('right', 2)], right=3, extra=5)
print(list(d.items())[1:])
class Mapping:
    def keys(self):
        return iter(['mapping'])
    def __getitem__(self, key):
        return 19
d.update(Mapping())
print(d['mapping'], len(d))
try:
    d.update([('kept', 8), ('bad', 1, 2)])
except ValueError:
    print('bad-pair', d['kept'], 'bad' in d)
for call in [lambda: d.get(), lambda: d.pop(), lambda: d.clear(1), lambda: d.get('left', default=0)]:
    try:
        call()
    except TypeError:
        print('arity')

# fromkeys preserves one value reference and original equal key identity.
shared = []
d = make().fromkeys(['x', 'y', 'x'], shared)
d['x'].append(9)
print(list(d), d['y'], d['x'] is d['y'])
other = make()
other.update([('y', shared), ('x', shared)])
print(d == other)

# Empty pop has no hash callback, including invalid hashable-key objects.
events.clear()
d = make()
try:
    d.pop(BadHash())
except KeyError:
    print('empty-pop-KeyError')
except ValueError:
    print('empty-pop-hash-error')
print(d.pop(Key('empty'), 31), events)

# A C99 Map export keeps its aliases when crossing the Python adapter.
def native_create(): return {}
def native_put(mapping, key, value): mapping[key] = value
def native_erase(mapping, key): del mapping[key]
def native_get(mapping, key): return mapping.get(key)
def expose(mapping): return mapping

raw = native_create()
native_key = ('native', 1)
native_put(raw, native_key, None)
d = expose(raw)
print(d[('native', 1)], len(d))
view = d.keys()
native_put(raw, 'outside', 8)
print(len(view), list(view))
d[('native', 1)] = 31
print(native_get(raw, native_key))
d['inside'] = 7
print(native_get(raw, 'inside'))
native_erase(raw, 'outside')
print('outside' in d, list(d.values()))
del d['inside']
print(native_get(raw, 'inside'))
d.update([('merge', 19)])
print(native_get(raw, 'merge'))
d.pop(('native', 1))
print(native_get(raw, native_key))
d.clear()
print(len(d), native_get(raw, 'merge'))
