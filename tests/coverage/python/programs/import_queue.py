# Covers: stdlib.queue stdlib._queue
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
