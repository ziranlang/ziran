# Covers: stdlib.secrets stdlib.random builtin.range builtin.KeyError builtin.TypeError
# Calls: stdlib.random.Random.choice stdlib.random.Random.randbytes stdlib.random.SystemRandom.getrandbits stdlib.random.SystemRandom.randbytes stdlib.random.SystemRandom.seed stdlib.random.SystemRandom.setstate stdlib.secrets.SystemRandom stdlib.secrets.choice stdlib.secrets.SystemRandom.getrandbits stdlib.secrets.SystemRandom.randbytes stdlib.secrets.SystemRandom.seed stdlib.secrets.SystemRandom.setstate
import random
from collections import deque
from secrets import choice, SystemRandom

class Indexed:
    def __len__(self):
        return 1

    def __getitem__(self, index):
        return index + 100

print(choice({0: 'mapped'}), choice(b'x'), choice(range(11, 15, 4)))
print(choice(range(1, 10**9, 3)) % 3)
for seq in ({7: 'missing'}, {1}, iter([1]), None):
    try:
        print(choice(seq))
    except (KeyError, TypeError) as exc:
        print(type(exc).__name__)
print(choice(deque([9])), choice(Indexed()))
rng = random.Random(37)
print(rng.choice(range(1, 100, 2)), rng.choice('🌙a'), list(rng.randbytes(n=5)))
public = SystemRandom(7)
original = random.SystemRandom(7)
for system in (public, original):
    print(system.seed(99), len(system.randbytes(n=17)), system.getrandbits(k=0))
    for op in (system.getstate, lambda: system.setstate(None)):
        try:
            op()
        except NotImplementedError as exc:
            print(str(exc))
