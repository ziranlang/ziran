"""Drain a backlog across a refill, checking FIFO order and queue sizes."""
import queue


def drain(kind, count):
    pending = kind()
    for i in range(count):
        pending.put_nowait(i)
    split = count // 2
    total = 0
    for i in range(split):
        item = pending.get_nowait()
        if item != i:
            raise AssertionError((i, item))
        total += item
    for i in range(count, count + split):
        pending.put_nowait(i)
    print(pending.qsize())
    for i in range(split, count + split):
        item = pending.get_nowait()
        if item != i:
            raise AssertionError((i, item))
        total += item
    print(pending.empty(), pending.qsize(), total)


drain(queue.SimpleQueue, 131072)
