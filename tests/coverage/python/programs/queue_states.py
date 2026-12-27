# Covers: stdlib.queue.Empty stdlib.queue.Full stdlib.queue.ShutDown stdlib.queue.Queue stdlib.queue.LifoQueue stdlib.queue.PriorityQueue
# Reads: stdlib.queue.Full.args stdlib.queue.ShutDown.args
import queue

for cls in (queue.Queue, queue.LifoQueue, queue.PriorityQueue):
    pending = cls(maxsize=1)
    try:
        pending.get_nowait()
    except queue.Empty as error:
        print(type(error).__name__, error.args, str(error), pending.empty())
    pending.put(1)
    try:
        pending.put_nowait(2)
    except queue.Full as error:
        print(type(error).__name__, error.args, str(error), pending.qsize())
    pending.shutdown(immediate=True)
    try:
        pending.get_nowait()
    except queue.ShutDown as error:
        print(type(error).__name__, error.args, str(error), pending.empty())
    try:
        pending.put_nowait(3)
    except queue.ShutDown as error:
        print(type(error).__name__, error.args, str(error), pending.qsize())
    pending.join()
