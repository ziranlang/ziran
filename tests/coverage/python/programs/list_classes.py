# Covers: ClassDef builtin.list builtin.tuple
class St(list):
    def push(self, x): self.append(x); return self
    def peek(self): return self[-1]
s = St([1, 2]).push(3); print(s, s.peek(), len(s), s + [4], s[1:], type(s[1:]).__name__, 2 in s, [x * 2 for x in s], s == [1, 2, 3], isinstance(s, list), s.pop(), s, sorted(s, reverse=True), s.index(2))
class Mat(list):
    def __add__(self, o): return Mat(a + b for a, b in zip(self, o))
    def __getitem__(self, i): return super().__getitem__(i % len(self))
    def __eq__(self, o): return 'eq'
print(Mat([1, 2]) + Mat([3, 4]), Mat([1, 2])[5], Mat() == 1)
s += [9]; s.extend([7, 8]); s.insert(0, 0); s.sort(); s.reverse(); s[0] = 5; del s[1]; s[1:2] = [4, 4]; print(s, type(s).__name__, s * 2, sum(s), max(s), list(s), tuple(s))
class Tp(tuple):
    def __new__(cls, *a): return super().__new__(cls, a)
    @property
    def x(self): return self[0]
t = Tp(1, 2, 3); print(t, t.x, len(t), t == (1, 2, 3), hash(t) == hash((1, 2, 3)), t[1:], {t: 1}[(1, 2, 3)], t + (4,)); a, *b = t; print(a, b)
