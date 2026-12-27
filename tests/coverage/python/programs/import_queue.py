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
