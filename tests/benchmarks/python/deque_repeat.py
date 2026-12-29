"""Repeat a short history many times while keeping only the most recent items."""
from collections import deque


# Both paths run in the same image. The explicit list measures the cost of
# building all copies before discarding the prefix on the current runner.
mode, copies = input().split()
materialize = mode == 'list'
start = int(copies)
history = deque(range(9), maxlen=19)
history.popleft()
history.popleft()
# Seven source items, two full copies and the last five values.
expected = [4, 5, 6, 7, 8] + list(range(2, 9)) * 2
total = 0
for count in range(start, start + 24):
    if materialize:
        result = deque((list(history) * count)[-history.maxlen:], history.maxlen)
    else:
        result = history * count
    if list(result) != expected or result.maxlen != 19:
        raise AssertionError(result)
    total += sum(result)
print(materialize, start, list(history), total)
