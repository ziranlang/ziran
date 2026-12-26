# Covers: stdlib._collections stdlib._heapq stdlib._bisect stdlib._random
# Calls: stdlib.collections.deque.pop
from _collections import deque
from _heapq import heapify, heappop
from _bisect import bisect_left
from _random import Random

rng = Random(135)
values = [rng.getrandbits(10) for i in range(8)]
heapify(values)
ordered = [heappop(values) for i in range(8)]
queue = deque(ordered)
print(queue.popleft(), queue.pop(), bisect_left(ordered, 500), ordered)
