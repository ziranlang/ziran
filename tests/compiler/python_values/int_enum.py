import enum, json, math, operator
from enum import IntEnum, auto
def show(name, f):
    try: r = repr(f())
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, "=>", r)
class N(enum.IntEnum):
    ONE = 1
    TWO = 2
    THREE = 3
    DOS = 2
class A(IntEnum):
    X = auto()
    Y = auto()
class C(enum.Enum):
    R = 1
show("repr", lambda: N.TWO)
show("str", lambda: str(N.TWO))
show("fstr", lambda: f"{N.TWO} {N.TWO:03d} {N.TWO!r} {N.TWO:>4}")
show("format", lambda: "{} {:d}".format(N.TWO, N.TWO))
show("percent", lambda: "%d %s %x" % (N.TWO, N.TWO, N.THREE))
show("name", lambda: (N.TWO.name, N.TWO.value))
show("alias", lambda: N.DOS is N.TWO)
show("list", lambda: list(N))
show("call", lambda: N(3))
show("bad call", lambda: N(9))
show("item", lambda: N["ONE"])
show("auto", lambda: [A.X, A.Y, A.Y + 1])
show("eq", lambda: [N.TWO == 2, 2 == N.TWO, N.TWO == 2.0, N.TWO != 2, N.TWO == 3, N.ONE == True, N.TWO == A.Y, N.TWO == "2", N.TWO is N.TWO, C.R == 1, N.ONE == C.R])
show("lt", lambda: [N.ONE < N.TWO, N.ONE < 2, 1 < N.TWO, N.TWO >= 2, 2.5 > N.TWO, N.TWO <= 1])
show("lt str", lambda: N.ONE < "a")
show("add", lambda: [N.ONE + 1, 1 + N.ONE, N.ONE + N.TWO, N.TWO + 1.5, 1.5 + N.TWO])
show("sub", lambda: [N.ONE - 3, 3 - N.ONE])
show("mul", lambda: [N.TWO * 3, 3 * N.TWO, N.TWO * "ab", "ab" * N.TWO, [0] * N.THREE])
show("div", lambda: [N.THREE / 2, 3 / N.TWO, N.THREE // 2, 7 // N.TWO, N.THREE % 2, 7 % N.THREE])
show("pow", lambda: [N.TWO ** 3, 3 ** N.TWO, pow(N.TWO, 3)])
show("bits", lambda: [N.TWO | 1, 1 | N.TWO, N.THREE & 2, 3 & N.TWO, N.THREE ^ 1, 1 << N.TWO, N.TWO << 1, 8 >> N.TWO, N.THREE >> 1])
show("divmod", lambda: divmod(N.THREE, 2))
show("unary", lambda: [-N.TWO, +N.TWO, ~N.TWO, abs(N.TWO), not N.TWO])
show("type", lambda: [type(N.TWO + 1).__name__, type(N.TWO).__name__, type(-N.TWO).__name__])
show("add str", lambda: N.ONE + "a")
show("isinstance", lambda: [isinstance(N.TWO, int), isinstance(N.TWO, N), isinstance(N.TWO, enum.Enum), isinstance(N.TWO, IntEnum), issubclass(N, int), isinstance(C.R, int)])
show("dict", lambda: [{2: "a"}[N.TWO], {N.TWO: "a"}[2], N.TWO in {2: 1}, 2 in {N.TWO}, len({N.ONE, 1, 1.0})])
show("hash", lambda: hash(N.TWO) == hash(2))
show("index", lambda: ["abc"[N.TWO], [5, 6, 7][N.ONE], [5, 6, 7][N.ONE:N.THREE], list(range(N.TWO)), (1, 2)[N.ONE]])
show("conv", lambda: [int(N.TWO), float(N.TWO), bool(N.TWO), bin(N.TWO), hex(N.TWO), chr(N.TWO + 64), round(N.TWO), complex(N.TWO)])
show("sum", lambda: [sum(N), max(N), min(N), sorted([N.THREE, 2, N.ONE])])
show("json", lambda: json.dumps([N.TWO, {"a": N.ONE}]))
show("math", lambda: [math.sqrt(N.ONE), math.floor(N.TWO), math.pow(N.TWO, 2)])
show("list index", lambda: [[1, 2].index(N.TWO), [1, 2].count(N.TWO), N.TWO in [2], N.TWO in range(3)])
show("bytes", lambda: bytes([N.TWO, 3]))
show("zero", lambda: N.TWO / 0)
def ip():
    x = 5
    x += N.TWO
    x *= N.TWO
    x |= N.ONE
    return x
show("inplace", ip)
class M(IntEnum):
    A = 1
    def double(self): return self * 2
    @property
    def next(self): return self + 1
    def __str__(self): return "m" + self.name
show("method", lambda: [M.A.double(), M.A.next, str(M.A), f"{M.A}", repr(M.A)])
F = IntEnum("F", "P Q")
show("functional", lambda: [F.P, F.Q + 1, list(F)])
show("round", lambda: round(N.TWO))
show("bytes n", lambda: bytes(N.TWO))
show("slice", lambda: "abcdef"[N.TWO:])
show("rep", lambda: "ab" * N.TWO)
show("format specs", lambda: [f"{N.TWO:03d}", format(N.TWO, ">4"), "{:x}".format(N.TWO), "%d" % N.TWO])
show("format own str", lambda: [f"{M.A:>4}", "{}".format(M.A), "%s %d" % (M.A, M.A)])
show("format own str as int", lambda: f"{M.A:d}")
