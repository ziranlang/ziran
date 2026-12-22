"""An access must cost the same in a small and in a large dictionary."""
import time


def fill(size):
    d = {}
    for i in range(size):
        d["k" + str(i)] = i
    return d


def measure(d, s, keys, other):
    start = time.time()
    for k in keys:
        d[k] += 1
    for k in other:
        if k in d or d.get(k, 0):
            print("wrong")
        d[k] = 1
        del d[k]
        s.add(k)
        s.discard(k)
    return time.time() - start


work = []
for size in (100, 20000):
    d = fill(size)
    keys = ["k" + str(i % size) for i in range(3000)]
    other = ["m" + str(i) for i in range(3000)]
    s = set(d)
    work.append(min(measure(d, s, keys, other) for i in range(3)))
# Copying or comparing the whole dictionary on each access makes this 200.
print("constant" if work[1] < work[0] * 10 else "grows " + str(work))
