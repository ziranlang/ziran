# Covers: stdlib.queue.SimpleQueue stdlib.queue.Empty stdlib.queue.SimpleQueue.put stdlib.queue.SimpleQueue.put_nowait stdlib.queue.SimpleQueue.get stdlib.queue.SimpleQueue.get_nowait stdlib.queue.SimpleQueue.empty stdlib.queue.SimpleQueue.qsize
import queue

q = queue.SimpleQueue()
print(queue.SimpleQueue.empty(q), queue.SimpleQueue.qsize(q))
print(queue.SimpleQueue.put(q, 'first', block=False), queue.SimpleQueue.put_nowait(q, 2))
print(queue.SimpleQueue.qsize(q), queue.SimpleQueue.get(q), queue.SimpleQueue.get_nowait(q))
try:
    queue.SimpleQueue.get(q, block=False)
except queue.Empty as error:
    print(type(error) is queue.Empty, error.args, q.empty())
print(isinstance(q, queue.SimpleQueue), type(q) is queue.SimpleQueue)
put = queue.SimpleQueue.put
get = queue.SimpleQueue.get
print(put(q, item=9, timeout=-1), get(q, timeout=0))
for operation in (lambda: get(), lambda: queue.SimpleQueue.empty([]), lambda: put(1, 2),
                  lambda: get(None), lambda: put(q), lambda: q.get(timeout=-1),
                  lambda: q.empty(1), lambda: q.put_nowait(), lambda: q.put(1, True, None, 3),
                  lambda: q.get_nowait(1), lambda: q.qsize(1)):
    try:
        print(operation())
    except (TypeError, ValueError) as error:
        print(type(error).__name__, error.args)
for value in ('bad', [], {}, float('nan'), float('inf'), -1.0, False, 0.0):
    q.put_nowait(item='queued')
    try:
        print(q.get(timeout=value))
    except (TypeError, ValueError, OverflowError) as error:
        print(type(error).__name__, error.args, q.get_nowait())
for operation in (lambda: q.get(timeout=0.0), lambda: q.get(block=False, timeout=-1)):
    try:
        operation()
    except queue.Empty as error:
        print(error.args, q.empty())
