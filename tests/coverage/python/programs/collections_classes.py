# Covers: stdlib.collections
# Calls: stdlib.collections.ChainMap stdlib.collections.ChainMap.get stdlib.collections.ChainMap.new_child stdlib.collections.ChainMap.pop stdlib.collections.Counter stdlib.collections.Counter.copy stdlib.collections.Counter.elements stdlib.collections.Counter.items stdlib.collections.Counter.most_common stdlib.collections.Counter.subtract stdlib.collections.Counter.total stdlib.collections.Counter.update stdlib.collections.OrderedDict stdlib.collections.OrderedDict.move_to_end stdlib.collections.OrderedDict.popitem stdlib.collections.UserString stdlib.collections.UserString.find stdlib.collections.UserString.isalpha stdlib.collections.UserString.lower stdlib.collections.UserString.replace stdlib.collections.UserString.split stdlib.collections.UserString.startswith stdlib.collections.UserString.upper stdlib.collections.defaultdict stdlib.collections.defaultdict.get stdlib.collections.defaultdict.items stdlib.collections.deque stdlib.collections.deque.append stdlib.collections.deque.appendleft stdlib.collections.deque.copy stdlib.collections.deque.count stdlib.collections.deque.extend stdlib.collections.deque.index stdlib.collections.deque.insert stdlib.collections.deque.popleft stdlib.collections.deque.remove stdlib.collections.deque.reverse stdlib.collections.deque.rotate stdlib.collections.namedtuple
from collections import Counter, OrderedDict, defaultdict, deque, namedtuple, ChainMap, UserDict, UserList, UserString
import collections, collections.abc
def t(n, f):
    try: r = f(); print(n, r, type(r).__name__)
    except Exception as e: print(n, type(e).__name__, e)
c = Counter('abracadabra')
t('c1', lambda: c); t('mc', lambda: c.most_common(2)); t('miss', lambda: c['zz']); t('tot', lambda: c.total())
t('el', lambda: sorted(c.elements())); t('add', lambda: c + Counter('abc')); t('sub', lambda: c - Counter('aaab')); t('or', lambda: c | Counter(z=3)); t('and', lambda: c & Counter('aab'))
t('eq', lambda: (c == Counter(c), c == dict(c), c <= c, c < c, Counter(a=0) == Counter()))
t('isin', lambda: (isinstance(c, dict), issubclass(Counter, dict), isinstance(c, collections.abc.Mapping), isinstance(deque(), collections.abc.MutableSequence), Counter.__mro__))
def upd():
    d = Counter(); d.update('aab'); d.update({'a': 3}); d.update(a=1, q=2); d.subtract('ab'); d['x'] += 1; del d['nope']; return d, dict(d), list(d.items())
t('upd', upd); t('fk', lambda: Counter.fromkeys('ab')); t('cp', lambda: (c.copy() == c, c.copy() is c)); t('neg', lambda: (-Counter(a=-2, b=1), +Counter(a=-2, b=1)))
def iadd():
    d = Counter('ab'); d += Counter('b'); d -= Counter('a'); d |= Counter(k=2); d &= Counter(b=1, k=5); return d
t('iadd', iadd); t('float', lambda: Counter(a=1.5) + Counter(a=0.5))
t('tuplekeys', lambda: Counter([(1, 2), (1, 2), 3, 3.0, True, 1]))
class MyC(Counter):
    def __setitem__(self, k, v): super().__setitem__(k, v * 1); self.last = k
    def top(self): return self.most_common(1)[0][0]
t('sub', lambda: (MyC('hello').top(), MyC('hello'), MyC('hello').last, MyC('x').copy()))
o = OrderedDict([('a', 1), ('b', 2), ('c', 3)])
def od():
    o.move_to_end('a'); o.move_to_end('c', last=False); r = list(o); return r, o.popitem(), o.popitem(last=False), o, OrderedDict()
t('od', od); t('odeq', lambda: (OrderedDict(a=1, b=2) == OrderedDict(b=2, a=1), OrderedDict(a=1, b=2) == dict(b=2, a=1), OrderedDict(a=1) | {'z': 1}, {'z': 1} | OrderedDict(a=1)))
t('odfk', lambda: (OrderedDict.fromkeys('ab'), list(reversed(OrderedDict.fromkeys('ab'))), OrderedDict(a=1).copy()))
class LRU(OrderedDict):
    def __init__(self, n, *a, **k): self.n = n; super().__init__(*a, **k)
    def __getitem__(self, k): v = super().__getitem__(k); self.move_to_end(k); return v
    def __setitem__(self, k, v):
        super().__setitem__(k, v)
        if len(self) > self.n: del self[next(iter(self))]
def lru():
    l = LRU(2); l['a'] = 1; l['b'] = 2; l['a']; l['c'] = 3; return l, list(l.items()), 'b' in l, l.get('b', 0)
t('lru', lru); t('lruk', lambda: LRU(2)['x'])
d = defaultdict(list)
def dd():
    d['x'].append(1); d['x'].append(2); d['y']; return d, dict(d), d.default_factory, d.get('nope'), 'nope' in d
t('dd', dd); t('dd2', lambda: defaultdict(int, a=1) | {'b': 2}); t('dd3', lambda: defaultdict()['x']); t('dd4', lambda: defaultdict(3)); t('dd5', lambda: defaultdict(None, [(1, 2)]))
def nest():
    n = defaultdict(lambda: defaultdict(int)); n['a']['b'] += 1; n['a']['c'] += 2; return {k: dict(v) for k, v in n.items()}
t('nest', nest)
class Keyed(defaultdict):
    def __missing__(self, k): self[k] = k * 2; return self[k]
t('keyed', lambda: (Keyed()['ab'], Keyed(None, a=1)))
q = deque([1, 2, 3], maxlen=3)
def dq():
    q.append(4); q.appendleft(0); r = [repr(q)]; q.rotate(1); r.append(list(q)); q.rotate(-2); r.append(list(q)); q.extend('ab'); r.append(q.copy()); return r, q.maxlen, len(q), q[0], q[-1], 'a' in q
t('dq', dq); t('dqe', lambda: deque().pop()); t('dqe2', lambda: deque().popleft()); t('dqi', lambda: deque([1])[5]); t('dqm', lambda: deque([], -1))
def dq2():
    x = deque(range(10)); x.remove(4); del x[0]; x.insert(2, 'i'); x[1] = 'z'; x.reverse(); return x, x.index('i'), x.count(5), x + deque([1]), x * 2, x == deque(x), x < deque([99]), list(reversed(x)), bool(deque())
t('dq2', dq2)

# A bounded repeat keeps the suffix, including any partial first copy.
class Copies:
    def __init__(self, count):
        self.count = count

    def __index__(self):
        return self.count


def repeated(count):
    marker = []
    source = deque([0, marker, 2, 3], 5)
    source.popleft()
    right = source * count
    left = count * source
    alias = source
    source *= count
    marker.append('shared')
    return right, right == left == source, alias is source, right is not source


for factor in (Copies(4), Copies('bad'), True, False, -2, 1.5, 2.0, None,
               10**9, 2**61, 2**62, 2**63, -(2**63), Copies(2**65)):
    t('repeat', lambda: repeated(factor))


def repeat_iter(size, limit, count):
    items = deque(range(size), limit)
    forward = iter(items)
    backward = reversed(items)
    items *= count
    result = []
    for it in (forward, backward):
        for _ in range(2):
            try:
                result.append(next(it, 'stop'))
            except RuntimeError as exc:
                result.append(str(exc))
    return items, result


for size, limit in ((0, 0), (1, 1), (3, 3), (3, 5), (3, None)):
    for count in (0, 1, 2):
        print(repeat_iter(size, limit, count))


# Existing iterators must see replacements in the live ring after a left pop.
items = deque([0, 1, 2, 3])
items.popleft()
forward, backward = iter(items), reversed(items)
items[0], items[-1] = 7, 9
print(list(forward), list(backward))


def mut():
    x = deque([1, 2]); 
    for i in x: x.append(i)
def bfs():
    x = deque([0]); n = 0
    while x:
        y = x.popleft(); n += y
        if y < 500: x.extend((2 * y + 1, 2 * y + 2))
    return n
t('bfs', bfs)
P = namedtuple('P', 'x y')
p = P(1, y=2)
t('nt', lambda: (p, p.x, p[1], p == (1, 2), hash(p) == hash((1, 2)), p._asdict(), p._replace(x=5), P._make([3, 4]), P._fields, len(p), list(p), p + (3,), P.__doc__, isinstance(p, tuple), P.__mro__))
t('nt1', lambda: P(1)); t('nt2', lambda: P(1, 2, 3)); t('nt3', lambda: P(1, 2, z=1)); t('nt4', lambda: P(1, x=1)); t('nt5', lambda: P()); t('nt6', lambda: p._replace(q=1)); t('nt7', lambda: P._make([1]))
def sets(): p.x = 3
t('nts', sets)
def sets2(): p.z = 3
t('nts2', sets2)
t('ntd', lambda: (namedtuple('D', 'a b c', defaults=[1, 2])(0), namedtuple('D', 'a b', defaults=[1])._field_defaults, namedtuple('D', ['a', 'def', 'a'], rename=True)._fields))
t('nte', lambda: namedtuple('D', 'a def')); t('nte2', lambda: namedtuple('D', 'a a')); t('nte3', lambda: namedtuple('D', '_a')); t('nte4', lambda: namedtuple('1', 'a'))
class V(namedtuple('V', 'x y')):
    __slots__ = ()
    def __new__(cls, x, y=0): return super().__new__(cls, x, y)
    def __add__(self, o): return V(self.x + o.x, self.y + o.y)
    @property
    def norm(self): return self.x ** 2 + self.y ** 2
    def __str__(self): return f'<{self.x},{self.y}>'
t('v', lambda: (V(1) + V(2, 3), str(V(1)), V(3, 4).norm, V(1, 2)._replace(y=9), sorted([V(2, 1), V(1, 5)]), {V(1, 2): 'k'}[V(1, 2)]))
def un(): (a, b), *r = [p, P(7, 8)]; return a, b, r
t('un', un)
def ma():
    match p:
        case P(x, 2): return x
t('match', ma)
m = ChainMap({'a': 1}, {'a': 2, 'b': 3})
def cm():
    k = m.new_child({'z': 9}); k['q'] = 1; return m['a'], m['b'], list(m), len(m), m, k, k.parents, dict(k), 'b' in k, m.get('x', 5), k.maps[0], m == {'a': 1, 'b': 3}
t('cm', cm); t('cme', lambda: m['nope']); t('cmp', lambda: m.pop('b')); t('cmpi', lambda: ChainMap().popitem())
class U(UserDict):
    def __setitem__(self, k, v): super().__setitem__(k.lower(), v)
    def __getitem__(self, k): return super().__getitem__(k.lower())
    def __contains__(self, k): return super().__contains__(k.lower())
def ud():
    u = U({'Aa': 1}, B=2); u.update(C=3); return u, u['AA'], 'b' in u, len(u), sorted(u), u.pop('a' 'a'), u.data, u.get('zz', 0), isinstance(u, dict), u == {'b': 2, 'c': 3}, u.copy()
t('ud', ud); t('ude', lambda: U()['q'])
class L(UserList):
    def total(self): return sum(self.data)
def ul():
    l = L([3, 1]); l.append(2); l.sort(); l += [5]; return l, l.total(), l[1:], type(l[1:]).__name__, l + [1], l == [1, 2, 3, 5], len(l), 2 in l, l.index(3), l * 2, [x for x in l], L(l).data is l.data, l.pop(), min(l)
t('ul', ul)
def us():
    s = UserString('Hello'); return s, s.upper(), s + ' x', s[1], s[1:3], len(s), s == 'Hello', 'ell' in s, s.split('l'), type(s.lower()).__name__, s.replace('l', 'L'), hash(s) == hash('Hello'), s.startswith('He'), f'{s}', s < 'I', [str(x) for x in s], s.find('l'), s.isalpha()
t('us', us)
t('names', lambda: (deque.__name__, Counter.__module__, collections.OrderedDict is OrderedDict, repr(deque), repr(P), P.__name__, str(Counter)))
class C(dict):
    def get(self, k, d=None): return ('get', k)
    def keys(self): return ['kk']
    def clear(self): print('clear')
c = C(a=1)
print(c['a'], c.get('a'), c.get('z'), c.keys(), len(c), 'a' in c, dict(c.items()))
try: print(c['z'])
except KeyError as e: print('KeyError', e)
c['b'] = 2; del c['a']; print(c, list(c)); c.clear(); print(c)
