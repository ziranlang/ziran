# Covers: Compare AugAssign ISub ITruediv IPow IMatMult
class E:
    def __init__(self, n): self.n = n
    def __eq__(self, o): return ('eq', self.n, o)
    def __ne__(self, o): return ['ne', self.n]
    def __lt__(self, o): return E('lt')
    def __gt__(self, o): return NotImplemented
    def __repr__(self): return f"E({self.n})"
e = E(1)
print(e == 2, e != 2, e < 3, 3 > e, 2 == e, e < e < e)
try: print(e > 2)
except TypeError as x: print(x)
try: print(e <= 2)
except TypeError as x: print(x)
if e < 2: print("yes")
print(not (e == 1), e in [3], [e == 1, 5], bool(e < 1), 1 < 2 < 3, 1 < 3 < 2, 1 < 2 > 1 == 1.0)
class M:
    def __init__(self, v): self.v = v
    def __isub__(self, o): self.v -= o; return self
    def __itruediv__(self, o): self.v = self.v / o; return self
    def __ifloordiv__(self, o): self.v //= o; return self
    def __ipow__(self, o): self.v **= o; return self
    def __imod__(self, o): return NotImplemented
    def __mod__(self, o): return M(self.v % o)
    def __ilshift__(self, o): self.v <<= o; return self
    def __iand__(self, o): self.v &= o; return self
    def __imatmul__(self, o): self.v = ('mat', o); return self
m = k = M(12)
m -= 2; m //= 3; m **= 3; m <<= 1; m &= 0xff; print(m is k, m.v)
m /= 4; print(m.v, m is k); m %= 5; print(m.v, m is k); k @= 3; print(k.v)
x = 7; x /= 2; print(x); x //= 1; print(x); x = 7; x %= 4; x **= 2; x <<= 2; x >>= 1; x |= 1; x ^= 3; print(x)
d = {1: 2}; d2 = d; d |= {3: 4}; print(d2); s = {1}; t = s; s |= {2}; s -= {1}; print(t); l = [1]; q = l; l += (2,); l *= 2; print(q)
w = "a%s"; w %= 3; print(w); tt = (1,); tt += (2,); print(tt)
print(sorted([3, 1, 2]), max([1, 5.0, 2]), (1, 2) < (1, 3), [1, [2]] == [1, [2.0]], {1: 2} == {1: 2.0}, None == 0, None != None)
