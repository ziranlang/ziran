# Covers: builtin.int builtin.str builtin.list builtin.hasattr
def t(f):
    try: print(repr(f()))
    except Exception as e: print(type(e).__name__, e)
t(lambda: {1}.__contains__(1)); t(lambda: [1, 2].__len__()); t(lambda: (5).__add__(3)); t(lambda: 'ab'.__contains__('a')); t(lambda: [1].__getitem__(0))
t(lambda: {1: 2}.__getitem__(1)); t(lambda: 'a'.__eq__('a')); t(lambda: 'a'.__eq__(1)); t(lambda: (5).__lt__(6)); t(lambda: (5).__add__('a')); t(lambda: [1].__iter__().__next__())
t(lambda: (1, 2).__hash__() == hash((1, 2))); t(lambda: (5).__str__()); t(lambda: 'x'.__repr__()); t(lambda: (3).__bool__()); t(lambda: (2.5).__int__()); t(lambda: (5).__index__())
t(lambda: [3, 1].__add__([2])); t(lambda: (7).__radd__(1)); t(lambda: (7).__rsub__(1)); t(lambda: 'a'.__mod__(()));  t(lambda: (5).__format__('03d'))
f = [1, 2].__contains__; t(lambda: f(2)); t(lambda: list(filter({1, 2}.__contains__, [1, 5, 2]))); t(lambda: list(map({'a': 1}.__getitem__, 'a')))
t(lambda: int.__add__(2, 3)); t(lambda: str.__len__('abc')); t(lambda: list.__contains__([1], 1)); t(lambda: dict.__getitem__({1: 5}, 1)); t(lambda: object.__repr__(3)[:10]); t(lambda: hasattr([], '__len__')); t(lambda: hasattr(5, '__len__')); t(lambda: hasattr({}, '__iter__')); t(lambda: hasattr(5, '__iter__'))
x = [1]; t(lambda: x.__setitem__(0, 9)); t(lambda: x.__iadd__([4])); t(lambda: x); t(lambda: x.__delitem__(0)); t(lambda: x); t(lambda: (1).__neg__()); t(lambda: (-1).__abs__()); t(lambda: {1}.__or__({2})); t(lambda: (6).__divmod__(4)); t(lambda: (6).__pow__(2)); t(lambda: (6).__truediv__(4)); t(lambda: None.__eq__(None)); t(lambda: str.__add__('a', 'b')); t(lambda: list(map(str.__len__, ['a', 'bb']))); t(lambda: 'abc'.__getitem__(slice(1))); t(lambda: 'b'.__class__.__name__)
class C:
    @classmethod
    def s(cls): cls.log = ["c"]
    def u(self): print(self.log); self.log.append(3); self.add(self.log.append, "x"); f=self.log.append; f(4); print(self.log)
    def add(self, f, /, *a, **k): f(*a, **k)
C.s(); C().u()
