# Covers: stdlib.secrets builtin.IndexError builtin.ValueError
# Calls: stdlib.secrets.randbelow stdlib.secrets.randbits
from secrets import choice, randbits, randbelow, token_bytes

print(choice(('only',)), choice('x'), choice([1, 2, 3]) in [1, 2, 3])
print(choice(seq='🌙'), randbits(k=0), randbelow(exclusive_upper_bound=1))
for n in (0, 1, 7, 32, 53):
    print(0 <= randbits(n) < (1 << n))
for n in (1, 2, 129, 999999937):
    print(0 <= randbelow(n) < n)
for op in [lambda: choice([]), lambda: randbits(-1), lambda: randbelow(0), lambda: token_bytes(-2)]:
    try:
        op()
    except (ValueError, IndexError) as exc:
        print(type(exc).__name__, str(exc))
