"""Functions and generators made in a comprehension share its variables."""
rows = ["milk", "tea"]
a = [lambda: row for row in rows]
b = [lambda: row for at, row in enumerate(rows, 1) if at > 0]
c = {k: (lambda: k) for k in rows}
print(a[0](), a[1](), b[0](), b[1](), c["milk"]())
d = []
for row in rows:
    d.append(lambda: row)
print(d[0](), list((lambda: r) for r in rows)[0]())
e = [(lambda: (x, y)) for x in range(3) for y in range(x)]
print(e[0](), len(e), [f(1) for f in [lambda z: z + i for i in range(4)]])
g = [lambda: (p, q, s) for p, (q, *s) in [(1, "ab"), (2, "cde")]]
print(g[0]())
h = {lambda: k for k in "ab"}
print([f() for f in h], [list(v for _ in range(2)) for v in rows], [f() for f in [lambda: [r + w for r in rows] for w in "xy"]])
gen = (lambda: n for n in range(3))
first = next(gen); print(first()); second = next(gen); print(first(), second())
its = [(m for _ in range(1)) for m in range(3)]
print([next(i) for i in its])
