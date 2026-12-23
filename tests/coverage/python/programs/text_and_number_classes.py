# Covers: ClassDef builtin.str builtin.int builtin.float builtin.set builtin.bytes
class Tag(str):
    def __new__(cls, v, color='red'):
        s = super().__new__(cls, v); s.color = color; return s
    def shout(self): return self.upper() + '!'
t = Tag('abc', color='blue'); print(t, t.color, t.shout(), len(t), t + 'd', t == 'abc', t[1], t in 'xabcx', {'abc': 1}[t], f'{t:>5}', t.split('b'), isinstance(t, str), repr(t), '-'.join([t, t]), 'b' in t, t < 'b', '%s' % t, [c for c in t])
class Pos(int):
    def __new__(cls, v):
        if v < 0: raise ValueError('neg')
        return super().__new__(cls, v)
    def __repr__(self): return f'Pos({int(self)})'
    def double(self): return Pos(self * 2)
p = Pos(5); print(p, p + 1, p.double(), p == 5, p < 6, [10, 20, 30, 40, 50, 60][p], range(p), hash(p) == hash(5), p / 2, -p, isinstance(p, int), {5: 'x'}[p], str(p), '%d' % p, max(p, 3), sum([p, p]))
class M(float):
    def __str__(self): return f'{float(self):.2f}m'
m = M(2.5); print(m, m * 2, m + m, m > 2, round(m), int(m), abs(M(-1.5)), f'{m:.1f}')
class Us(set):
    def add(self, x): super().add(x * 2); return self
u = Us([1]); u.add(4); print(u == {1, 8}, len(u), 8 in u, sorted(u), sorted(u | {3}), isinstance(u, set))
class By(bytes): pass
print(By(b'ab') + b'c', len(By(b'xyz')), By(b'a') == b'a')
