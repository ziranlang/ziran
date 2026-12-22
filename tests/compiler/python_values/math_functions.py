# Python's math module on pseudorandom and special values.
import math

seed = 11
def rnd():
    global seed
    seed = (seed * 6364136223846793005 + 1442695040888963407) % (2 ** 64)
    return seed >> 11
def unit(): return rnd() / 2 ** 53
def wide():
    x = (unit() + 0.5) * 2.0 ** (rnd() % 60 - 30)
    return -x if rnd() % 2 else x
def huge(): return (unit() + 0.5) * 2.0 ** (rnd() % 2000 - 1000) * (1 if rnd() % 2 else -1)
def out(name, f, args):
    try: r = f(*args)
    except Exception as e: r = type(e).__name__ + ": " + str(e)
    print(name, args, "=>", repr(r))
N = 12
for i in range(N):
    a, b, u, h, g = wide(), wide(), unit() * 2 - 1, huge(), huge()
    out("tan", math.tan, (a,)); out("asin", math.asin, (u,)); out("acos", math.acos, (u,)); out("atan", math.atan, (a,))
    out("sin", math.sin, (a,)); out("cos", math.cos, (a,)); out("exp", math.exp, (u * 50,)); out("log", math.log, (abs(a),)); out("pow", math.pow, (abs(a), u * 9))
    out("sinh", math.sinh, (u * 20,)); out("cosh", math.cosh, (u * 20,)); out("tanh", math.tanh, (u * 5,)); out("asinh", math.asinh, (a,)); out("acosh", math.acosh, (1 + abs(a),)); out("atanh", math.atanh, (u,))
    out("exp2", math.exp2, (u * 50,)); out("expm1", math.expm1, (u * 5,)); out("log1p", math.log1p, (u,)); out("log2", math.log2, (abs(a),)); out("log10", math.log10, (abs(a),)); out("cbrt", math.cbrt, (a,)); out("atan2", math.atan2, (a, b))
    out("hypot", math.hypot, (a, b)); out("hypot3", math.hypot, (a, b, u, a * u)); out("hypoth", math.hypot, (h, g)); out("dist", math.dist, ((a, b, u), (b, u, a)))
    out("degrees", math.degrees, (a,)); out("radians", math.radians, (a,)); out("fmod", math.fmod, (a, b)); out("fmodh", math.fmod, (h, g)); out("remainder", math.remainder, (a, b)); out("remainderh", math.remainder, (h, g))
    out("modf", math.modf, (a,)); out("frexp", math.frexp, (h,)); out("ldexp", math.ldexp, (u, rnd() % 2300 - 1200)); out("copysign", math.copysign, (a, b)); out("ulp", math.ulp, (h,)); out("nextafter", math.nextafter, (h, g))
    xs = [huge() if i % 3 == 0 else wide() for j in range(rnd() % 12)]
    out("fsum", math.fsum, (xs + [-x for x in xs[:5]] + [u],))
    n, k = rnd() % 200, rnd() % 200
    p, q = rnd() * (rnd() if i % 2 else 1), rnd() % 1000 * rnd()
    out("comb", math.comb, (n, k)); out("perm", math.perm, (n, k)); out("factorial", math.factorial, (n,)); out("gcd", math.gcd, (p, q, 6 * p)); out("lcm", math.lcm, (p, -q)); out("isqrt", math.isqrt, (p,))
    out("isclose", math.isclose, (a, a * (1 + u * 3e-9))); out("prod", math.prod, ([a, 2, n],))
S = [0.0, -0.0, 1.0, -1.0, 2, -2, 0.5, float("inf"), float("-inf"), float("nan"), 5e-324, 2.2250738585072014e-308, 1.7976931348623157e308, True, 10 ** 400, 2 ** 70, "a", None, 0, 750, 171]
F = {"acos": math.acos, "acosh": math.acosh, "asin": math.asin, "asinh": math.asinh, "atan": math.atan, "atanh": math.atanh, "cbrt": math.cbrt, "ceil": math.ceil, "cos": math.cos, "cosh": math.cosh, "degrees": math.degrees, "exp": math.exp, "exp2": math.exp2, "expm1": math.expm1, "fabs": math.fabs, "floor": math.floor, "frexp": math.frexp, "gcd": math.gcd, "hypot": math.hypot, "isfinite": math.isfinite, "isinf": math.isinf, "isnan": math.isnan, "isqrt": math.isqrt, "lcm": math.lcm, "log": math.log, "log10": math.log10, "log1p": math.log1p, "log2": math.log2, "modf": math.modf, "radians": math.radians, "sin": math.sin, "sinh": math.sinh, "sqrt": math.sqrt, "tan": math.tan, "tanh": math.tanh, "trunc": math.trunc, "ulp": math.ulp}
for n in F:
    for x in S: out("edge " + n, F[n], (x,))
for x in [0, 1, 5, 20, 25, -1, 2.0, "a"]: out("edge factorial", math.factorial, (x,))
G = {"atan2": math.atan2, "copysign": math.copysign, "fmod": math.fmod, "remainder": math.remainder, "pow": math.pow, "nextafter": math.nextafter, "hypot": math.hypot, "isclose": math.isclose, "gcd": math.gcd, "comb": math.comb, "perm": math.perm, "log": math.log}
for n in G:
    for x in S[:18:2]:
        for y in S[:16:3]:
            if n in ("comb", "perm") and x in (10 ** 400, 2 ** 70) and y not in (0, 1, 2): continue
            if n in ("comb", "perm") and y in (10 ** 400, 2 ** 70): continue
            out("edge2 " + n, G[n], (x, y))
for v in ([], [1], [0.1] * 10, [float("inf"), 1.0], [float("inf"), float("-inf")], [float("nan")], [1e308, 1e308], [1e16, 1.0, 1e-16], ["a"], 5): out("edge fsum", math.fsum, (v,))
out("edge prod", math.prod, ([],)); out("edge prod2", lambda: math.prod([2, 3], start=5), ()); out("edge isclose", lambda: math.isclose(1, 1.1, rel_tol=0.2), ()); out("edge isclose2", lambda: math.isclose(1, 1.1, abs_tol=-1), ())
for i in (0, 1, -1, 1025, -1080, -1074, 10 ** 30, -10 ** 30, 2.0, True): out("edge ldexp", math.ldexp, (1.0, i))
out("edge dist", math.dist, ([1], [1, 2])); out("edge perm", math.perm, (5,)); out("edge perm2", math.perm, (5, None)); out("edge arity", lambda: math.sin(), ())
print("consts =>", math.pi, math.e, math.tau, math.inf, math.nan, type(math.pi).__name__)
