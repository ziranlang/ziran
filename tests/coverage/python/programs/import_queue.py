# Covers: stdlib.queue stdlib._queue stdlib.queue.Full stdlib.queue.LifoQueue stdlib.queue.PriorityQueue stdlib.queue.Queue stdlib.queue.ShutDown
# Calls: stdlib.queue.LifoQueue.empty stdlib.queue.LifoQueue.full stdlib.queue.LifoQueue.get stdlib.queue.LifoQueue.get_nowait stdlib.queue.LifoQueue.join stdlib.queue.LifoQueue.put stdlib.queue.LifoQueue.put_nowait stdlib.queue.LifoQueue.qsize stdlib.queue.LifoQueue.shutdown stdlib.queue.LifoQueue.task_done stdlib.queue.PriorityQueue.empty stdlib.queue.PriorityQueue.full stdlib.queue.PriorityQueue.get stdlib.queue.PriorityQueue.get_nowait stdlib.queue.PriorityQueue.join stdlib.queue.PriorityQueue.put stdlib.queue.PriorityQueue.put_nowait stdlib.queue.PriorityQueue.qsize stdlib.queue.PriorityQueue.shutdown stdlib.queue.PriorityQueue.task_done stdlib.queue.Queue.empty stdlib.queue.Queue.full stdlib.queue.Queue.get stdlib.queue.Queue.get_nowait stdlib.queue.Queue.join stdlib.queue.Queue.put stdlib.queue.Queue.put_nowait stdlib.queue.Queue.qsize stdlib.queue.Queue.shutdown stdlib.queue.Queue.task_done
import queue
from _queue import SimpleQueue, Empty

q = SimpleQueue()
q.put('first')
q.put_nowait('second')
print(q.qsize(), q.get(), q.get_nowait(), q.empty())
try:
    q.get_nowait()
except Empty:
    print('empty')

for cls in (queue.Queue, queue.LifoQueue, queue.PriorityQueue):
    tasks = cls(maxsize=3)
    for n in (3, 1, 2):
        tasks.put(n)
    print(tasks.qsize(), tasks.full())
    try:
        tasks.put_nowait(4)
    except queue.Full:
        print('full')
    tasks.shutdown()
    while not tasks.empty():
        print(tasks.get_nowait())
        tasks.task_done()
    tasks.join()
    try:
        tasks.get()
    except queue.ShutDown:
        print('stopped')

# A blocking timeout is validated before consuming or adding an item, even
# when no wait is needed. Nonblocking and unbounded puts ignore the timeout.
for cls in (queue.Queue, queue.LifoQueue, queue.PriorityQueue):
    tasks = cls(2)
    tasks.put_nowait(item=17)
    for invalid in (lambda: tasks.put_nowait(2, item=3),
                    lambda: tasks.put_nowait(other=2), lambda: tasks.put_nowait(),
                    lambda: tasks.put_nowait(3, 4), lambda: tasks.get_nowait(4),
                    lambda: tasks.get_nowait(x=42)):
        try:
            invalid()
        except TypeError as exc:
            print(str(exc), tasks.qsize(), tasks.unfinished_tasks)
    for timeout in (-1, -0.25, 'bad', []):
        for action in (lambda: tasks.get(timeout=timeout),
                       lambda: tasks.put(42, timeout=timeout)):
            try:
                print(action())
            except (ValueError, TypeError) as exc:
                print(type(exc).__name__, str(exc), tasks.qsize(), tasks.unfinished_tasks)
    tasks.put(23, False, -1)
    print(tasks.get(False, -1), tasks.get(timeout=0))
    tasks.task_done()
    tasks.task_done()
    tasks.join()
    tasks.shutdown()
    for action in (lambda: tasks.get(timeout=-1), lambda: tasks.put(1, timeout=-1)):
        try:
            action()
        except queue.ShutDown:
            print('shutdown first')

pending = queue.Queue()
pending.put(None, timeout=-1)
print(pending.get_nowait() is None)
pending.task_done()
for i in range(257):
    pending.put_nowait(i)
print(sum(pending.get_nowait() for _ in range(140)), pending.qsize())
for i in range(257, 330):
    pending.put_nowait(i)
print([pending.get_nowait() for _ in range(3)], pending.qsize())
pending.shutdown(immediate=True)
print(pending.empty(), pending.qsize(), pending.unfinished_tasks)
for i in range(143):
    pending.task_done()
pending.join()
