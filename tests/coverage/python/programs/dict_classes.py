# Covers: ClassDef builtin.dict
class Cnt(dict):
    def __missing__(self, k): return 0
    def add(self, k): self[k] += 1; return self
c = Cnt(a=1).add('a').add('b'); print(c, c['zz'], c.get('zz'), len(c), 'a' in c, list(c), c == {'a': 2, 'b': 1}, isinstance(c, dict), type(c).__name__)
class Low(dict):
    def __setitem__(self, k, v): super().__setitem__(k.lower(), v)
    def __getitem__(self, k): return super().__getitem__(k.lower())
    def __contains__(self, k): return super().__contains__(k.lower())
    def __repr__(self): return 'Low' + super().__repr__()
l = Low(); l['AbC'] = 1; l['X'] = 2; print(l, l['ABC'], 'x' in l, {**l}, dict(l), sorted(l.items()), l.pop('x'), l)
class At(dict):
    __getattr__ = dict.__getitem__
    __setattr__ = dict.__setitem__
a = At(x=1); a.y = 2; print(a.x, a.y, a, a | {'z': 3}, a.copy())
for k, v in a.items(): print(k, v, end=';')
print()
import json; print(json.dumps(c), json.dumps({'l': l}))
class Ld(dict):
    def __init__(self, *a, limit=2, **k): self.limit = limit; super().__init__(*a, **k)
    def __setitem__(self, k, v):
        if len(self) >= self.limit: del self[next(iter(self))]
        super().__setitem__(k, v)
d = Ld(limit=2); d[1] = 1; d[2] = 2; d[3] = 3; print(d, d.limit, d.keys(), d.values(), bool(d), d.setdefault(5, 6), d)
