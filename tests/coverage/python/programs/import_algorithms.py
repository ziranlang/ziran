# Covers: stdlib.bisect stdlib.heapq stdlib.functools stdlib.random stdlib.bisect.bisect_left stdlib.bisect.bisect_right stdlib.heapq.heapify stdlib.heapq.heappop stdlib.heapq.heappush stdlib.functools.reduce stdlib.random.Random stdlib.random.randint stdlib.random.seed
# Calls: stdlib.random.Random.getrandbits stdlib.random.Random.random
import bisect
import heapq
import functools
import random

values = [3, 1, 4, 1, 5, 9]
heapq.heapify(values)
heapq.heappush(values, 2)
ordered = [heapq.heappop(values) for _ in range(len(values))]
print(ordered, bisect.bisect_left(ordered, 1), bisect.bisect_right(ordered, 1))
print(functools.reduce(lambda a, b: a + b, ordered, 0))
random.seed(42)
print([random.randint(1, 100) for _ in range(5)])
stream = random.Random(-4294967303)
print(stream.getrandbits(32), stream.getrandbits(48), int(stream.random() * 1000000))
