# Covers: builtin.type builtin.isinstance builtin.issubclass
class M(type):
    def __len__(cls): return 3
    def __iter__(cls): return iter([1,2])
    def __contains__(cls,x): return x==1
    def __getitem__(cls,i): return i*2
    def __eq__(cls,o): return True
    def __hash__(cls): return 4
    def __add__(cls,o): return "add"
    def __repr__(cls): return "<M>"
    def __bool__(cls): return False
    def __lt__(cls,o): return True
    def __call__(cls,*a): return ("made",a)
class Q(metaclass=M): pass
print(len(Q), list(Q), 1 in Q, 2 in Q, Q[4], Q==5, hash(Q), Q+1, Q, bool(Q), Q<Q, Q(1))
class M(type):
    def __instancecheck__(cls, x):
        print('check', cls.__name__); return x == 5 or type.__instancecheck__(cls, x)
    def __subclasscheck__(cls, c): return c is int or super().__subclasscheck__(c)
class Q(metaclass=M): pass
class R(Q): pass
print(isinstance(5, Q), isinstance(6, Q), isinstance(Q(), Q), isinstance(R(), Q), isinstance(6, (str, Q)), isinstance('', (str, Q)))
print(issubclass(int, Q), issubclass(str, Q), issubclass(R, Q), issubclass(int, (str, R)))
class L(type):
    def __len__(cls): return len(cls.items)
class S(metaclass=L):
    items = [1, 2]
    def __eq__(self, o): return True
    def __repr__(self): return 's'
    def __hash__(self): return 1
print(len(S), S == 1, S == S, S() == 1, S, S(), {S: 1}[S], S.__repr__(S()), S.__eq__(S(), 3), bool(S), S is type(S()))
S.items = [1]; print(len(S), S.items)
class Reg(type):
    all = {}
    def __new__(m, n, b, d): c = super().__new__(m, n, b, d); m.all[n] = c; return c
    def __getitem__(c, k): return c.all[k]
    def __iter__(c): return iter(c.all)
class A(metaclass=Reg): pass
class B(A): pass
print(A['B'] is B, list(B), sorted(A), 'A' in A)
